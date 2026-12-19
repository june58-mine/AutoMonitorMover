# AutoMonitorMover

메인 모니터에서 다른 앱이 새로 켜지거나 포커스가 전환될 때, 지정해 둔 앱(예: Spotify, Antigravity 등)을 보조 모니터로 자동 이동 후 최대화해 주는 초경량 Windows Win32 유틸리티입니다.

## 주요 기능

- **실시간 창 전환/실행 감지**: `SetWinEventHook` (`EVENT_SYSTEM_FOREGROUND`, `EVENT_OBJECT_SHOW`) 기반으로 메인 모니터의 새 앱 실행 및 포커스 전환을 즉시 감지
- **보조 모니터 자동 이동 & 최대화**: 이동 대상 앱이 메인 모니터에 있을 때 자동으로 보조 모니터로 옮긴 뒤 최대화 (`SW_SHOWMAXIMIZED`)
- **유연한 규칙 & 트리거 필터**:
  - 이동할 앱 목록 등록 (프로세스명 또는 창 제목 키워드)
  - 선택적 트리거 필터 (비워두면 모든 다른 앱 전환 시 동작, 지정 시 해당 앱/키워드에서만 동작)
- **시스템 트레이 & GUI 설정 창**:
  - 트레이 우클릭 메뉴: 일시정지/다시 시작, 설정 열기, Windows 시작 시 자동 실행, 업데이트 확인, 종료
  - 현재 실행 중인 앱 목록에서 클릭으로 간편하게 규칙 추가/삭제
- **업데이트 확인 창**: GitHub Releases API를 통해 최신 버전 및 릴리즈 노트 확인

## 빌드 방법 (MinGW-w64)

```bat
build.bat
```

빌드가 완료되면 `build\AutoMonitorMover.exe` 단일 실행 파일이 생성됩니다.

## 설정 파일 (`config.ini`)

실행 파일과 같은 폴더에 UTF-8 `config.ini`가 자동 생성됩니다.

```ini
enabled=1
target_monitor=
move_apps=Spotify.exe|Antigravity.exe
trigger_filters=
```
