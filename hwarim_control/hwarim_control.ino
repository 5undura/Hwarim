// 화림 B (제어부) — Arduino Mega 2560
// 초음파 3개: 1 → 바람(블로워 B1~B4) / 2 → 빛(할로겐 H1~H4) / 3 → 물(펌프 P1~P4)
// 사람이 NEAR_CM 보다 가까이 오면 켜짐, 멀어지면 꺼짐
// 시리얼 115200
//
// [출력] 상태가 바뀔 때만:  # 빛 켜짐 / # 바람 꺼짐 ...
// [명령] (시리얼 모니터 줄 끝 = "새 줄")
//   1 ~ 12   → 그 모듈 하나만 켜기/끄기 (자동으로 수동 모드 전환)
//              1 B1 · 2 B2 · 3 H1 · 4 H2 · 5 B3 · 6 B4 · 7 H3 · 8 H4 · 9~12 P1~P4 (지금 배선 기준)
//   H1 255   → 이름 + 세기(0~255)로 켜기 (수동 모드 전환)
//   SEQ      → 1번부터 12번까지 하나씩 1초씩 켰다 끔
//   OFF      → 전부 끔
//   AUTO     → 자동 모드로 복귀 (초음파로 켜짐)
//   DIST     → 거리값 보기 켜기/끄기 (기본 꺼짐)
//   ?        → 현재 상태

// ===== 바꾸기 쉬운 설정 =====
const int  NEAR_CM      = 100;    // 이 거리(cm)보다 가까우면 "사람 있음"
const uint8_t HITS_NEED = 3;     // 연속 몇 번 감지돼야 켤지 (잡음 방지)
const unsigned long HOLD_MS     = 500;   // 사람이 사라진 뒤 이만큼 더 유지 (깜빡임 방지)
const unsigned long PUMP_MAX_MS = 1500;  // 펌프 연속 최대 시간. 넘으면 끄고, 사람이 떠났다 다시 와야 재작동
const uint8_t LIGHT_LEVEL = 255; // 켤 때 세기 (0~255)
const uint8_t WIND_LEVEL  = 255;
const uint8_t WATER_LEVEL = 255;
// 모듈 번호 배치 (지금 배선: 블로워 2개 · 할로겐 2개씩 번갈아, 핀 2~9 순서대로)
// 그룹별 모듈 인덱스 (0 = 시리얼 1번). 배선을 바꾸면 여기만 수정
const uint8_t WIND[4]  = {0, 1, 4, 5};    // 블로워: 시리얼 1, 2, 5, 6
const uint8_t LIGHT[4] = {2, 3, 6, 7};    // 할로겐: 시리얼 3, 4, 7, 8
const uint8_t WATER[4] = {8, 9, 10, 11};  // 펌프:   시리얼 9~12
// 할로겐 서서히 켜기 (켜지는 순간 전류 폭주 → 어댑터 꺼짐/메가 리셋 방지)
const uint8_t RAMP_STEP   = 4;   // 5ms마다 밝기 +4 → 약 0.3초에 최대
const unsigned long STAGGER_MS = 400;  // 할로겐 여러 개를 켤 때 하나씩 이 간격으로
// ===========================

const uint8_t NS = 3;                     // 초음파 개수
const uint8_t TRIG[NS] = {22, 24, 26};
const uint8_t ECHO[NS] = {23, 25, 27};

const uint8_t N = 12;
const uint8_t PIN[N]  = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 44};
const char*   NAME[N] = {"B1","B2","H1","H2","B3","B4","H3","H4","P1","P2","P3","P4"};
// 시리얼 번호 순서 = 모듈 순서 (위 WIND / LIGHT / WATER와 맞출 것)

uint8_t level[N];          // 목표 세기
uint8_t cur[N];            // 실제 출력 (할로겐은 서서히 따라감)
unsigned long startAt[N];  // 할로겐 시작 시각 (시간차)
unsigned long lastRamp = 0;
bool on[N];
unsigned long onSince[N];

int dist[NS];
uint8_t hits[NS];
bool seen[NS];
unsigned long lastNear[NS];
uint8_t sonarIdx = 0;
unsigned long lastSonar = 0;

bool autoMode = true;
bool showDist = false;
bool lightOn = false, windOn = false, waterOn = false;
bool pumpArmed = true;
unsigned long waterSince = 0;

char buf[24];
uint8_t len = 0;

bool isLight(uint8_t i) { for (uint8_t k = 0; k < 4; k++) if (LIGHT[k] == i) return true; return false; }

void setOutD(uint8_t i, int v, unsigned long delayMs) {
  v = constrain(v, 0, 255);
  level[i] = v;
  if (isLight(i) && v > cur[i]) {
    startAt[i] = millis() + delayMs;           // 서서히 켜기는 updateRamp()가 처리
  } else {
    cur[i] = v; analogWrite(PIN[i], v);        // 끄기·블로워·펌프는 바로
  }
  if (v > 0 && !on[i]) { on[i] = true; onSince[i] = millis(); }
  if (v == 0) on[i] = false;
}
void setOut(uint8_t i, int v) { setOutD(i, v, 0); }
void setGroup(const uint8_t* g, uint8_t v) {
  for (uint8_t k = 0; k < 4; k++) setOutD(g[k], v, isLight(g[k]) ? k * STAGGER_MS : 0);
}

void updateRamp() {
  if (millis() - lastRamp < 5) return;
  lastRamp = millis();
  for (uint8_t i = 0; i < N; i++) {
    if (!isLight(i) || cur[i] >= level[i]) continue;
    if ((long)(millis() - startAt[i]) < 0) continue;
    int nv = cur[i] + RAMP_STEP; if (nv > level[i]) nv = level[i];
    cur[i] = nv; analogWrite(PIN[i], nv);
  }
}

void waitMs(unsigned long ms) { unsigned long t = millis(); while (millis() - t < ms) updateRamp(); }
void allOff() { for (uint8_t i = 0; i < N; i++) setOut(i, 0); lightOn = windOn = waterOn = false; }

void printStatus() {
  Serial.print("# 자동 모드: "); Serial.println(autoMode ? "켜짐" : "꺼짐");
  for (uint8_t i = 0; i < N; i++) {
    Serial.print("# "); Serial.print(NAME[i]); Serial.print("(핀 ");
    Serial.print(PIN[i]); Serial.print(") = "); Serial.println(level[i]);
  }
}

void goManual() {
  if (autoMode) { autoMode = false; allOff(); Serial.println("# 수동 모드 (AUTO 입력하면 자동 복귀)"); }
}

void runSeq() {
  goManual();
  Serial.println("# 하나씩 테스트 시작");
  for (uint8_t i = 0; i < N; i++) {
    Serial.print("# "); Serial.print(i + 1); Serial.print(" "); Serial.print(NAME[i]); Serial.println(" 켜짐");
    setOut(i, 255); waitMs(1000); setOut(i, 0); waitMs(300);
  }
  Serial.println("# 테스트 끝");
}

void handleLine(char* s) {
  for (char* p = s; *p; p++) *p = toupper(*p);
  if (strcmp(s, "OFF") == 0)  { allOff(); Serial.println("# 전부 끔"); return; }
  if (strcmp(s, "?") == 0)    { printStatus(); return; }
  if (strcmp(s, "SEQ") == 0)  { runSeq(); return; }
  if (strcmp(s, "DIST") == 0) { showDist = !showDist; Serial.println(showDist ? "# 거리값 표시 켜짐" : "# 거리값 표시 꺼짐"); return; }
  if (strcmp(s, "AUTO") == 0) { allOff(); autoMode = true; pumpArmed = true; Serial.println("# 자동 모드"); return; }

  // 숫자 1~12: 토글
  if (isdigit(s[0])) {
    int k = atoi(s);
    if (k < 1 || k > N) { Serial.println("# 1~12만 가능"); return; }
    goManual();
    uint8_t i = k - 1;
    setOut(i, on[i] ? 0 : 255);
    Serial.print("# "); Serial.print(k); Serial.print(" "); Serial.print(NAME[i]);
    Serial.println(on[i] ? " 켜짐" : " 꺼짐");
    return;
  }

  // 이름 + 세기
  char name[6]; int v;
  if (sscanf(s, "%5s %d", name, &v) == 2) {
    for (uint8_t i = 0; i < N; i++) {
      if (strcmp(name, NAME[i]) == 0) {
        goManual(); setOut(i, v);
        Serial.print("# "); Serial.print(NAME[i]); Serial.print(" = "); Serial.println(level[i]);
        return;
      }
    }
  }
  Serial.print("# 모르는 명령: "); Serial.println(s);
}

void readSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (len > 0) { buf[len] = 0; handleLine(buf); len = 0; }
    } else if (len < sizeof(buf) - 1) buf[len++] = c;
  }
}

int readCm(uint8_t i) {
  digitalWrite(TRIG[i], LOW);  delayMicroseconds(2);
  digitalWrite(TRIG[i], HIGH); delayMicroseconds(10);
  digitalWrite(TRIG[i], LOW);
  unsigned long us = pulseIn(ECHO[i], HIGH, 25000UL);
  return us == 0 ? 0 : (int)(us / 58);
}

bool isNear(uint8_t s) { return seen[s] && millis() - lastNear[s] < HOLD_MS; }

void updateNear(uint8_t s) {
  int d = dist[s];
  if (d > 0 && d < NEAR_CM) {
    if (hits[s] < 255) hits[s]++;
    if (hits[s] >= HITS_NEED) { seen[s] = true; lastNear[s] = millis(); }
  } else hits[s] = 0;
}

void report(const char* what, bool st) { Serial.print("# "); Serial.print(what); Serial.println(st ? " 켜짐" : " 꺼짐"); }

void autoControl() {
  // 빛: 초음파 2
  bool wantLight = isNear(1);
  if (wantLight != lightOn) { lightOn = wantLight; setGroup(LIGHT, lightOn ? LIGHT_LEVEL : 0); report("빛", lightOn); }

  // 바람: 초음파 1
  bool wantWind = isNear(0);
  if (wantWind != windOn) { windOn = wantWind; setGroup(WIND, windOn ? WIND_LEVEL : 0); report("바람", windOn); }

  // 물: 초음파 3 (최대 PUMP_MAX_MS, 사람이 떠나야 다시 작동)
  bool wantWater = isNear(2);
  if (!wantWater) pumpArmed = true;
  if (waterOn && millis() - waterSince > PUMP_MAX_MS) {
    waterOn = false; pumpArmed = false; setGroup(WATER, 0);
    Serial.println("# 물 꺼짐 (최대 시간 도달, 사람이 떠났다 다시 오면 재작동)");
  } else if (wantWater && pumpArmed && !waterOn) {
    waterOn = true; waterSince = millis(); setGroup(WATER, WATER_LEVEL); report("물", true);
  } else if (!wantWater && waterOn) {
    waterOn = false; setGroup(WATER, 0); report("물", false);
  }
}

void setup() {
  Serial.begin(115200);
  for (uint8_t i = 0; i < N; i++) { pinMode(PIN[i], OUTPUT); setOut(i, 0); }
  for (uint8_t i = 0; i < NS; i++) {
    pinMode(TRIG[i], OUTPUT); digitalWrite(TRIG[i], LOW);
    pinMode(ECHO[i], INPUT);
  }
  Serial.println("# 화림 제어부 시작 (자동: 초음파1=바람, 2=물, 3=빛 / 1~12 하나씩 / SEQ / OFF / AUTO / DIST)");
}

void loop() {
  updateRamp();
  readSerial();

  if (millis() - lastSonar >= 15) {
    lastSonar = millis();
    dist[sonarIdx] = readCm(sonarIdx);
    updateNear(sonarIdx);
    sonarIdx++;
    if (sonarIdx == NS) {
      sonarIdx = 0;
      if (showDist) {
        Serial.print("S");
        for (uint8_t i = 0; i < NS; i++) { Serial.print(","); Serial.print(dist[i]); }
        Serial.println();
      }
    }
  }

  if (autoMode) autoControl();
}
