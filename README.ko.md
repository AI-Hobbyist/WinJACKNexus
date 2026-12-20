# WinJACKNexus

[简体中文](README.md) · [日本語](README.ja.md) · [English](README.en.md) · [한국어](README.ko.md)

WinJACKNexus는 Windows x64에서 오디오를 실시간으로 처리하고 오디오와 MIDI 신호를 라우팅하는 프로그램입니다. 라이브 방송용 랙으로도 쓸 수 있습니다. 패치베이에서 JACK 포트를 연결해 장치, 믹서, Native Fx, VST 플러그인으로 신호 경로를 구성합니다. 자주 함께 쓰는 장치는 랙에 모아 전면 패널에서 조작하고 후면 패널에서 연결할 수 있습니다.

[릴리스 다운로드](https://github.com/AI-Hobbyist/WinJACKNexus/releases) · [설치 및 첫 실행](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Getting-Started) · [사용 설명서](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/User-Guide) · [자주 묻는 질문](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/FAQ)

> **[1.1 변경 사항 및 업그레이드 안내](Docs/CHANGELOG-1.1.md)**　1.1에서는 랙 보기, 신호 분배와 합산, 방송 송출을 지원합니다. 컨트롤 덱에는 다채널 피크 미터, 분석 도구, 라우드니스 미터가 추가되었습니다. [1.0.1](https://github.com/AI-Hobbyist/WinJACKNexus/releases/tag/1.0.1)에서 업그레이드할 때는 프로젝트를 먼저 백업하고 연결 변환 내역을 확인한 뒤 사본으로 저장하세요. 링크된 위키와 변경 기록은 중국어로 제공됩니다.

## 다운로드 및 실행

1. 통합 패키지 `WJN_Release.7z`의 압축을 풀고 `1_安装JACK.exe`를 실행합니다. 가상 오디오 케이블이 필요하면 `2_安装VAC.exe`도 실행합니다. 이미 정상 작동하는 소프트웨어의 설치 단계는 건너뛰어도 됩니다.
2. 폴더 구조를 유지한 채 `3_解压WinJACKNexus.7z`의 압축을 풉니다. 필요에 따라 `prerequisites/`에 있는 Microsoft Visual C++ 재배포 가능 패키지 x64 및 x86 버전을 설치한 뒤 `WinJACKNexus.exe`를 실행합니다.
3. JACK이 준비되지 않았으면 설정에 따라 자동으로 시작을 시도하거나 **JACK 서버 설정** 창이 열립니다. 드라이버, 장치, 샘플 레이트를 확인하고 **JACK 시작**을 누릅니다. JACK이 준비되면 프로그램이 계속 실행됩니다. 그 전에 설정 창을 닫으면 프로그램이 종료됩니다.
4. [패치베이](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Patchbay)에 **WASAPI 입력**을 추가하고 녹음 장치를 선택합니다. 신호가 들어오는 출력 하나를 모노 레벨 프로브에 연결한 뒤 **미터 브리지**에서 레벨을 확인합니다. 스피커를 연결하지 않아도 됩니다. **파일 → 프로젝트 저장**을 선택해 `.wjnproj` 파일로 저장합니다.

**증분 업데이트 패키지**를 사용하려면 해당 버전과 호환되는 전체 패키지가 설치되어 있어야 합니다. 프로젝트와 교체할 파일을 백업하고, 오디오 작업이 끝나면 프로그램을 정상 종료한 뒤 같은 상대 경로에 파일을 덮어쓰세요.

## 기능별 안내

| 작업 | 시작하기 |
| --- | --- |
| 오디오 인터페이스, 가상 케이블, MIDI 장치 연결 | [장치 노드](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Device-Nodes)에서 WASAPI 및 시스템 MIDI 입출력을 사용할 수 있습니다 |
| 신호 처리 경로 구성 및 재사용 | [랙](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Rack-View)에서 하위 그래프 중첩, 매개변수 매핑, 오디오와 MIDI 신호의 분배 및 병합, 랙 단위 가져오기와 내보내기를 지원합니다 |
| 믹싱과 모니터링 | [디지털 믹서](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Mixer)에는 AUX, Sub Mix, 모니터링과 FX 체인이 있습니다. [Classic Mixer](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Classic-Mixer)는 8, 16, 24채널 버전을 제공합니다 |
| 오디오 처리 | [Native Fx](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Native-Fx)에는 게이트, 31밴드 그래픽 EQ, 디에서, 컴프레서, 리미터, 딜레이, 파라메트릭 EQ, 리버브가 있습니다 |
| 외부 플러그인 불러오기 | 1.1 통합 패키지의 [VST 호스트](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/VST-Host)는 VST2와 VST3를 지원합니다. VST2 지원을 포함해 직접 빌드하려면 별도 SDK가 필요합니다 |
| MIDI 라우팅 및 음원 불러오기 | [MIDI Tools](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/MIDI-Tools)는 채널 분리, 16×16 매트릭스, SF2/SFZ 로더를 제공합니다 |
| 레벨과 라우드니스 확인 | [미터 브리지](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Meterbridge)에서 여러 프로브의 측정값을 한눈에 보고 이력 그래프와 CSV 기록을 사용할 수 있습니다 |
| 조작과 분석을 한곳에서 관리 | [컨트롤 덱](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Control-Deck)에 신호 스위치, 효과음 버튼, 게인 노브, 피크 미터, 분석 도구, 라우드니스 미터를 자유롭게 배치합니다 |
| 다른 장치로 오디오 송출 | [방송 및 원격 오디오](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Broadcast-System)는 여러 스트림, 로컬 모니터링, 독립 서버, WAV 또는 Opus 청취를 지원합니다 |
| 모양과 언어 변경 | [테마](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Themes)에서 색상, 글꼴, 배경을 바꿀 수 있습니다. 화면 언어는 중국어 간체, 일본어, 영어, 한국어를 지원합니다 |

## 랙에서 신호 연결하기

노드 라이브러리의 **하위 그래프**에서 랙을 추가합니다. 랙 노드를 두 번 클릭하면 랙 보기가 열립니다. 마우스 오른쪽 버튼을 눌러 **하위 그래프 편집**을 선택하면 노드 그래프에서 작업할 수 있습니다. 두 보기는 같은 장치와 연결을 사용합니다. 패널 순서를 바꿔도 신호 경로는 그대로입니다.

컴프레서를 예로 들어 **후면 패널**로 전환하고 각 채널을 아래 순서로 연결합니다. 화살표는 신호 방향입니다. 랙 I/O 내부에서는 번호가 같은 `EXT-IN`과 `SEND`, `RETURN`과 `EXT-OUT`이 각각 한 쌍으로 연결되어 있습니다.

`메인 그래프 소스 → EXT-IN → SEND → 컴프레서 → RETURN → EXT-OUT → 메인 그래프 대상`

- 최상위 랙 양쪽의 빈 잭을 마우스 오른쪽 버튼으로 클릭하고 **연결 대상**에서 메인 그래프 장치의 빈 포트를 선택합니다. **전면 패널**로 돌아가 **모든 매개변수**를 확인하고 **구성 요소 추가**로 자주 쓰는 컨트롤을 배치합니다.
- 잭 하나에는 케이블 하나를 연결합니다. 스피커와 레벨 프로브에 동시에 신호를 보내려면 분배 노드를 사용합니다. 여러 신호를 한 입력으로 모으려면 합산 노드를 사용합니다. 오디오는 유니티 게인으로 합산되므로 클리핑에 주의하세요.
- 이전 프로젝트를 열 때 **연결을 자동으로 변환했습니다**가 표시되면 **변환 내역 보기**에서 내용을 확인한 뒤 **사본 저장**으로 원본을 보존합니다. 랙 하나를 `.wjnrack` 파일로 내보내 다른 프로젝트에서 가져올 수 있습니다. 가져온 뒤 외부 포트를 다시 연결하세요. 외부 플러그인과 미디어 파일은 별도로 준비해야 합니다.

[랙 사용 설명서](WJN_RACK_VIEW_GUIDE.md)에서 랙 간 연결, 오프라인 장치 복구, 키보드 조작, 구버전 프로젝트를 옮기는 방법을 확인할 수 있습니다.

## 컨트롤 덱

메인 그래프나 하위 그래프에 컨트롤 덱 노드를 추가한 뒤 빠른 접근 표시줄에서 **컨트롤 덱 → 편집기 열기**를 선택합니다. 컨트롤을 드래그하거나 영역을 선택해 그룹으로 묶고, 배치를 잠그거나 항상 위에 표시할 수 있습니다. 클릭 통과가 켜져 있으면 Alt 키를 누른 채 마우스 왼쪽 버튼으로 조작합니다.

| 컨트롤 | 사용법 |
| --- | --- |
| 신호 스위치와 게인 노브 | 스위치는 기본적으로 켜져 있으며 한 번에 하나만 켜지는 그룹을 설정할 수 있습니다. MIDI 버전도 있습니다. 게인 노브는 해당 노드의 모든 채널을 함께 조절합니다 |
| 효과음 버튼 | 클릭하거나 전역 단축키를 누르면 스테레오 오디오가 처음부터 재생됩니다. 프로젝트에는 경로와 단축키가 저장됩니다. 오디오 파일은 별도로 보관하세요 |
| 피크 미터와 라우드니스 미터 | 피크는 채널별로 표시하고 라우드니스는 그룹 전체를 측정합니다. 라우드니스는 숫자 또는 미터로 표시할 수 있으며 백그라운드에서 CSV로 기록할 수 있습니다 |
| 분석 도구 | 오실로스코프, 스펙트로그램, 스펙트럼 막대그래프와 곡선, 극좌표 에너지 분포를 표시합니다. 마우스 오른쪽 버튼으로 표시 방식과 배치를 조절합니다 |

효과음 버튼과 MIDI 스위치를 제외한 오디오 컨트롤은 모노, 스테레오, 5.1, 7.1 버전을 제공합니다. 측정 노드에는 입력만 있습니다. 재생과 측정을 동시에 하려면 신호를 분배하세요. 라우드니스 CSV의 기본 저장 위치는 프로그램 폴더 아래의 `lufs_log`입니다. 쓰기 권한이 없으면 **전역 설정**에서 위치를 변경합니다.

## 방송 및 원격 오디오

메인 그래프의 `LAN & Remote Audio`에서 **방송 송출 노드**를 추가합니다. 처음에는 스테레오 스트림 하나가 만들어집니다. 모노, 5.1 또는 7.1로 바꾸거나 스트림을 더 추가해 그룹으로 관리할 수 있습니다. 신호를 해당 입력에 연결하고 필요하면 **실시간 모니터**를 켭니다. 서버 설정을 저장한 뒤 **송출 시작**을 누르고 스트림 전체 또는 개별 채널의 청취 주소를 복사합니다. 창을 닫아도 송출은 계속됩니다.

Rust로 작성한 독립 서버 `bc-server`는 WinJACKNexus, Qt, JACK을 설치하지 않아도 실행됩니다. 송출 제어에는 토큰이 필요하며 오디오는 UDP로 전송됩니다. 청취자는 인증 없이 HTTP 또는 HTTPS로 WAV나 Opus를 들을 수 있습니다. 서버는 오디오를 변환하지 않고 전달합니다. NGINX를 사용할 때는 UDP 전달을 별도로 설정하세요. HTTPS는 UDP 오디오 데이터를 암호화하지 않습니다.

[서버 설정 및 리버스 프록시](bc/server/README.md) · [명령줄 청취 도구](bc/listen/README.md) · [방송 사용 설명서](https://github.com/AI-Hobbyist/WinJACKNexus/wiki/Broadcast-System)

## 창과 설정

- 빠른 접근 표시줄에는 메인 그래프의 VST 인스턴스만 나옵니다. 랙, 메인 그래프 VST, 시스템 장치 버튼은 해당 항목이 있을 때 표시됩니다. 하위 그래프의 플러그인은 랙이나 노드 그래프에서 엽니다.
- 시스템 트레이에서 **전역 설정**을 엽니다. 트레이를 사용할 수 없을 때는 빠른 접근 표시줄에서 열 수 있습니다. **Windows 프로세스 우선순위**는 프로그램에 즉시 적용되고 이후 시작하는 jackd, VST 호스트와 스캐너에도 적용됩니다. 이미 실행 중인 자식 프로세스의 우선순위는 유지됩니다. 실시간 우선순위는 시스템 응답 속도에 영향을 줄 수 있습니다. Windows가 변경을 거부하면 이전 값으로 복원되고 오류가 표시됩니다.
- 디지털 믹서의 **채널 개요**와 **채널 상세**는 작업 표시줄에서 각각 미리 볼 수 있습니다. 채널을 전환하면 개요의 강조 표시와 메인 믹서의 스크롤 위치가 함께 바뀝니다. AUX Pre / Post 신호 경로는 [1.0.1 변경 기록](Docs/CHANGELOG-1.0.1.md)을 참고하세요.

## 빌드 및 라이선스

DAW Bridge, Carla 연동, 메인 세션 오디오 장치 관리는 계획 또는 개발 단계에 있습니다. 버전별 제공 범위는 [릴리스 노트](https://github.com/AI-Hobbyist/WinJACKNexus/releases)에서 확인하세요.

GitHub Actions에서 [Build full Release package](.github/workflows/release.yml)를 수동 실행한 뒤 `WinJACKNexus-Release-x64-VST3`를 다운로드합니다. 이 워크플로는 VST3만 활성화하며 프로그램 ZIP, SHA-256 체크섬, `prerequisites/` 폴더의 JACK2 및 Visual C++ 설치 프로그램을 제공합니다. 독립 서버는 [Build standalone broadcast server](.github/workflows/broadcast-server.yml)로 Windows x64, Linux x64, Linux ARM64용으로 빌드할 수 있습니다.

[개발 가이드](Develop/Development-Guide.md) · [랙 전면 패널 연동](Develop/Node/Rack-Front-Panel.md) · [테마 사용자 지정](Docs/Theme-Customization.md)

WinJACKNexus 자체 소스 코드에는 [AGPL-3.0](LICENSE)이 적용됩니다. Qt, JACK, VST SDK, FluidSynth, sfizz, BASS/BASSmix 등은 각각의 라이선스를 따릅니다. BASS 사용 조건은 패키지의 `licenses/bass.txt`와 `licenses/bassmix.txt`를 확인하세요.
