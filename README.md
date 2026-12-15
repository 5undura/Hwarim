# 화림 (Hwarim)

식물 생체전기 신호로 소리·비주얼이 반응하는 인터랙티브 전시의 아두이노 코드.

| 폴더 | 보드 | 역할 |
|---|---|---|
| `plant_test/` | 아두이노 우노 + BB-ADS1220 ×3 | 측정부. 식물 1~3 전압(mV)을 시리얼 115200으로 출력 (`p1,p2,p3,p4`, p4는 무시) |
| `hwarim_control/` | 아두이노 메가 2560 | 제어부. 초음파 3개로 사람 감지 → 블로워·할로겐·펌프 MOSFET 제어 (시리얼 115200) |

## 문서
- 코드 설명·작동 원리: [docs/CODE.md](docs/CODE.md)
- 센서 구성·핀표·배치도: [docs/HARDWARE.md](docs/HARDWARE.md)
- 단계별 배선 가이드 전체: [docs/wiring-guide.html](docs/wiring-guide.html) (내려받아 브라우저로 열기) · [온라인 버전](https://claude.ai/artifact/6wCj9pQxZmSj1QKLhDh4qV)

![배치도](docs/img/layout.png)

## 제어부 시리얼 명령
- `1`~`12`: 장치 하나 켜고 끄기 (1~4 블로워, 5~8 할로겐, 9~12 펌프)
- `AUTO`: 자동 모드 / `OFF`: 전부 끄기 / `SEQ`: 순서대로 테스트 / `DIST`: 거리값 표시 켜기·끄기 / `?`: 상태
