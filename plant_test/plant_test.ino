// 화림 측정부 테스트: 우노 + BB-ADS1220 x4
// 시리얼 모니터/플로터 115200
// 출력: 한 줄에 식물 1~4 전압(mV), 쉼표로 구분  ->  예) 12.345,-3.210,0.512,8.004
//       (아두이노 IDE 시리얼 플로터에서 선 4개로 보여요. TouchDesigner Serial DAT에서도 그대로 사용)
//
// 배선 (가이드 2·3단계)
//   SCLK(CLK) = 13, DOUT = 12, DIN = 11  (4개 공용)
//   CS#   : 보드1=10, 보드2=9, 보드3=8, 보드4=7
//   DRDY# : 보드1=2,  보드2=3, 보드3=4, 보드4=5
//   측정  : IN0(+) - IN1(-) 차동, 내부 기준 2.048V

#include <SPI.h>

const uint8_t N = 4;
const uint8_t CS[N]   = {10, 9, 8, 7};
const uint8_t DRDY[N] = {2, 3, 4, 5};

// ---- 설정 ----
const uint8_t GAIN_BITS = 0b000;   // 000=x1, 001=x2, 010=x4, 011=x8, 100=x16, 101=x32, 110=x64, 111=x128
const float   GAIN      = 1.0;     // 위와 같은 값으로
// --------------

const uint8_t CMD_RESET = 0x06, CMD_START = 0x08, CMD_WREG = 0x40, CMD_RREG = 0x20;
SPISettings ads(1000000, MSBFIRST, SPI_MODE1);

uint8_t cfg[4];
bool ok[N];

void writeRegs(uint8_t cs) {
  SPI.beginTransaction(ads); digitalWrite(cs, LOW);
  SPI.transfer(CMD_WREG | (0 << 2) | 3);          // reg0부터 4개
  for (uint8_t i = 0; i < 4; i++) SPI.transfer(cfg[i]);
  digitalWrite(cs, HIGH); SPI.endTransaction();
}
void readRegs(uint8_t cs, uint8_t *out) {
  SPI.beginTransaction(ads); digitalWrite(cs, LOW);
  SPI.transfer(CMD_RREG | (0 << 2) | 3);
  for (uint8_t i = 0; i < 4; i++) out[i] = SPI.transfer(0xFF);
  digitalWrite(cs, HIGH); SPI.endTransaction();
}
void command(uint8_t cs, uint8_t c) {
  SPI.beginTransaction(ads); digitalWrite(cs, LOW);
  SPI.transfer(c);
  digitalWrite(cs, HIGH); SPI.endTransaction();
}

// DRDY가 LOW 될 때까지 기다렸다가 24비트 읽기. 시간 초과면 false
bool readCode(uint8_t i, long &code) {
  unsigned long t0 = millis();
  while (digitalRead(DRDY[i]) == HIGH) { if (millis() - t0 > 200) return false; }
  SPI.beginTransaction(ads); digitalWrite(CS[i], LOW);
  long v = SPI.transfer(0xFF); v = (v << 8) | SPI.transfer(0xFF); v = (v << 8) | SPI.transfer(0xFF);
  digitalWrite(CS[i], HIGH); SPI.endTransaction();
  if (v & 0x800000) v |= 0xFF000000;   // 음수 부호 확장
  code = v;
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(1500);   // 시리얼 모니터가 열릴 시간
  for (uint8_t i = 0; i < N; i++) { pinMode(CS[i], OUTPUT); digitalWrite(CS[i], HIGH); pinMode(DRDY[i], INPUT); }
  SPI.begin();
  delay(100);

  cfg[0] = (0b0000 << 4) | (GAIN_BITS << 1) | 0;  // MUX = IN0-IN1, GAIN, PGA 사용
  cfg[1] = 0b000 << 5 | 0b00 << 3 | 1 << 2;       // 20SPS, 일반 모드, 연속 변환
  cfg[2] = 0b00 << 6 | 0b01 << 4;                 // 내부 2.048V, 50/60Hz 잡음 제거
  cfg[3] = 0x00;

  Serial.println("# 화림 측정부 테스트 시작");
  for (uint8_t i = 0; i < N; i++) {
    command(CS[i], CMD_RESET); delay(5);
    writeRegs(CS[i]);
    uint8_t back[4]; readRegs(CS[i], back);
    ok[i] = (back[0] == cfg[0] && back[1] == cfg[1] && back[2] == cfg[2] && back[3] == cfg[3]);
    Serial.print("# 보드 "); Serial.print(i + 1); Serial.print(" (CS "); Serial.print(CS[i]);
    Serial.print(", DRDY "); Serial.print(DRDY[i]); Serial.print("): ");
    Serial.print(ok[i] ? "OK" : "응답 없음");
    Serial.print("  | 보낸 값 ");
    for (uint8_t k = 0; k < 4; k++) { Serial.print(cfg[k], HEX); Serial.print(' '); }
    Serial.print("/ 읽은 값 ");
    for (uint8_t k = 0; k < 4; k++) { Serial.print(back[k], HEX); Serial.print(' '); }
    Serial.print("/ DRDY="); Serial.println(digitalRead(DRDY[i]));
    command(CS[i], CMD_START);
  }
  Serial.println("p1,p2,p3,p4");
}

void loop() {
  for (uint8_t i = 0; i < N; i++) {
    long code;
    if (ok[i] && readCode(i, code)) {
      float mv = code * (2048.0 / GAIN) / 8388608.0;   // 2.048V 기준, 24비트
      Serial.print(mv, 3);
    } else {
      Serial.print("nan");
    }
    Serial.print(i < N - 1 ? "," : "\n");
  }
}
