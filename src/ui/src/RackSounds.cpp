// SPDX-License-Identifier: AGPL-3.0-only
#include <WinJACKNexus/UI/RackSounds.hpp>
#include <WinJACKNexus/UI/ApplicationSettings.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QLoggingCategory>
#include <QPointer>
#include <QThread>
#include <QtEndian>

#include <Windows.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <wrl/client.h>
#include <xaudio2.h>
#include <array>
#include <atomic>
#include <memory>

namespace WinJACKNexus::UI
{
namespace
{
using Microsoft::WRL::ComPtr;
Q_LOGGING_CATEGORY(soundLog, "wjn.rack.sfx", QtWarningMsg)

struct ComScope
{
    explicit ComScope(DWORD mode) : result(CoInitializeEx(nullptr, mode)) {}
    ~ComScope()
    {
        if (SUCCEEDED(result))
            CoUninitialize();
    }
    const HRESULT result;
};

struct Wave
{
    WAVEFORMATEX format{};
    QByteArray pcm;
};

// Read on the playback thread for each gesture. Do not cache a file handle or
// depend on timestamp granularity when the user replaces a cue in place.
bool readWave(const QString &path, Wave &wave)
{
    constexpr qint64 limit = 4 * 1024 * 1024;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() < 44 || file.size() > limit)
        return false;
    const QByteArray bytes = file.read(limit + 1);
    if (bytes.size() < 44 || bytes.size() > limit || !bytes.startsWith("RIFF") ||
        bytes.sliced(8, 4) != "WAVE")
        return false;
    const auto *data = bytes.constData();
    const qint64 end = 8LL + qFromLittleEndian<quint32>(data + 4);
    if (end > bytes.size())
        return false;
    for (qint64 pos = 12; pos + 8 <= end;)
    {
        const QByteArrayView id(data + pos, 4);
        const quint32 length = qFromLittleEndian<quint32>(data + pos + 4);
        pos += 8;
        if (length > end - pos)
            return false;
        if (id == "fmt ")
        {
            if (length < 16 || qFromLittleEndian<quint16>(data + pos) != WAVE_FORMAT_PCM)
                return false;
            auto &format = wave.format;
            format.wFormatTag = WAVE_FORMAT_PCM;
            format.nChannels = qFromLittleEndian<quint16>(data + pos + 2);
            format.nSamplesPerSec = qFromLittleEndian<quint32>(data + pos + 4);
            format.nBlockAlign = qFromLittleEndian<quint16>(data + pos + 12);
            format.wBitsPerSample = qFromLittleEndian<quint16>(data + pos + 14);
            if (format.nChannels < 1 || format.nChannels > 2 || format.wBitsPerSample != 16 ||
                format.nBlockAlign != 2 * format.nChannels || format.nSamplesPerSec < 8000 ||
                format.nSamplesPerSec > 192000)
                return false;
            format.nAvgBytesPerSec = format.nBlockAlign * format.nSamplesPerSec;
        }
        else if (id == "data")
        {
            const auto &format = wave.format;
            if (!format.nBlockAlign || !length || length % format.nBlockAlign ||
                length > 5 * format.nAvgBytesPerSec)
                return false;
            wave.pcm = bytes.sliced(pos, length);
            return true;
        }
        pos += length + (length & 1);
    }
    return false;
}

struct DestroyVoice
{
    void operator()(IXAudio2Voice *voice) const
    {
        voice->DestroyVoice();
    }
};

struct Channel
{
    // DestroyVoice waits until XAudio2 has finished referencing the PCM.
    QByteArray data;
    std::unique_ptr<IXAudio2SourceVoice, DestroyVoice> voice;
};

class Output final : public QObject, private IXAudio2EngineCallback
{
  public:
    ~Output() override
    {
        close();
    }

    void close()
    {
        for (auto &channel : channels_)
        {
            channel.voice.reset();
            channel.data.clear();
        }
        master_.reset();
        if (engine_)
        {
            engine_->UnregisterForCallbacks(this);
            engine_.Reset();
        }
    }

    void play(RackSound sound, const QString &endpoint)
    {
        constexpr std::array names{"power-on.wav", "power-off.wav", "connect.wav", "disconnect.wav"};
        const size_t index = static_cast<size_t>(sound);
        if (index >= names.size())
            return;
        const auto path = QCoreApplication::applicationDirPath() + QStringLiteral("/sfx/") +
                          QString::fromLatin1(names[index]);
        Wave wave;
        if (!readWave(path, wave))
        {
            qCWarning(soundLog) << "Missing or unsupported rack sound" << path;
            return;
        }
        if (invalidated_.exchange(false))
            close();
        if (!master_ && !open(endpoint))
        {
            qCWarning(soundLog) << "Rack sound output is unavailable";
            return;
        }
        auto &channel = channels_[index];
        channel.voice.reset();
        IXAudio2SourceVoice *source = nullptr;
        if (FAILED(engine_->CreateSourceVoice(&source, &wave.format)))
        {
            close();
            return;
        }
        channel.voice.reset(source);
        channel.data = std::move(wave.pcm);
        XAUDIO2_BUFFER buffer{};
        buffer.Flags = XAUDIO2_END_OF_STREAM;
        buffer.AudioBytes = static_cast<UINT32>(channel.data.size());
        buffer.pAudioData = reinterpret_cast<const BYTE *>(channel.data.constData());
        if (FAILED(source->SubmitSourceBuffer(&buffer)) || FAILED(source->Start()))
        {
            close();
            qCWarning(soundLog) << "Could not play rack sound" << path;
            return;
        }
        qCDebug(soundLog) << "Playing" << names[index] << buffer.AudioBytes << "bytes";
    }

  private:
    bool open(const QString &endpoint)
    {
        if (!com_)
            com_ = std::make_unique<ComScope>(COINIT_MULTITHREADED);
        if (FAILED(com_->result) || FAILED(XAudio2Create(engine_.GetAddressOf())))
            return false;
        if (FAILED(engine_->RegisterForCallbacks(this)))
        {
            engine_.Reset();
            return false;
        }
        IXAudio2MasteringVoice *voice = nullptr;
        // A null endpoint follows the Windows default. A saved device is never
        // silently redirected if it disappears.
        const auto id = endpoint.toStdWString();
        if (FAILED(engine_->CreateMasteringVoice(&voice, XAUDIO2_DEFAULT_CHANNELS, XAUDIO2_DEFAULT_SAMPLERATE,
                                                 0, id.empty() ? nullptr : id.c_str(), nullptr,
                                                 AudioCategory_SoundEffects)))
        {
            close();
            return false;
        }
        master_.reset(voice);
        return true;
    }

    void STDMETHODCALLTYPE OnProcessingPassStart() override {}
    void STDMETHODCALLTYPE OnProcessingPassEnd() override {}
    void STDMETHODCALLTYPE OnCriticalError(HRESULT) override
    {
        invalidated_.store(true);
    }

    std::unique_ptr<ComScope> com_;
    std::atomic_bool invalidated_{false};
    ComPtr<IXAudio2> engine_;
    std::unique_ptr<IXAudio2MasteringVoice, DestroyVoice> master_;
    std::array<Channel, 4> channels_;
};

class Player final : public QObject
{
  public:
    explicit Player(QObject *parent) : QObject(parent)
    {
        output_->moveToThread(&thread_);
        connect(&thread_, &QThread::finished, output_, &QObject::deleteLater);
        auto &settings = ApplicationSettings::instance();
        connect(&settings, &ApplicationSettings::rackSoundsEnabledChanged, output_, &Output::close,
                Qt::QueuedConnection);
        connect(&settings, &ApplicationSettings::rackSoundDeviceChanged, output_, &Output::close,
                Qt::QueuedConnection);
        thread_.setObjectName(QStringLiteral("RackSounds"));
        thread_.start();
    }

    ~Player() override
    {
        thread_.quit();
        thread_.wait();
    }

    void post(RackSound sound, const QString &endpoint)
    {
        QMetaObject::invokeMethod(
            output_, [output = output_, sound, endpoint] { output->play(sound, endpoint); },
            Qt::QueuedConnection);
    }

  private:
    QThread thread_;
    Output *output_ = new Output;
};
}

QList<RackSoundOutput> rackSoundOutputs()
{
    QList<RackSoundOutput> result;
    ComScope com(COINIT_APARTMENTTHREADED);
    if (FAILED(com.result) && com.result != RPC_E_CHANGED_MODE)
        return result;
    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IMMDeviceCollection> devices;
    UINT count = 0;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&enumerator))) ||
        FAILED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices)) ||
        FAILED(devices->GetCount(&count)))
        return result;
    for (UINT i = 0; i < count; ++i)
    {
        ComPtr<IMMDevice> device;
        ComPtr<IPropertyStore> properties;
        LPWSTR id = nullptr;
        if (FAILED(devices->Item(i, &device)) || FAILED(device->OpenPropertyStore(STGM_READ, &properties)) ||
            FAILED(device->GetId(&id)))
            continue;
        PROPVARIANT name{};
        if (SUCCEEDED(properties->GetValue(PKEY_Device_FriendlyName, &name)) && name.vt == VT_LPWSTR &&
            name.pwszVal)
            result.push_back({QString::fromWCharArray(id), QString::fromWCharArray(name.pwszVal)});
        PropVariantClear(&name);
        CoTaskMemFree(id);
    }
    return result;
}

void playRackSound(RackSound sound)
{
    auto &settings = ApplicationSettings::instance();
    if (!settings.rackSoundsEnabled() || QCoreApplication::closingDown())
        return;
    static QPointer<Player> player;
    if (!player)
        player = new Player(QCoreApplication::instance());
    player->post(sound, settings.rackSoundDevice());
}
}
