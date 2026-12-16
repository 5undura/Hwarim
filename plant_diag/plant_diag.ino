// 화림 측정부 진단: 보드 1~3의 IN0, IN1 전압을 하나씩 따로 재요 (우노, 115200)
// 정상이면 IN0, IN1 둘 다 2.5V 근처 (흙 꼬치 → 2.5V 점 → 식물 → 잎 패드)
//   IN0 또는 IN1만 0V나 5V 쪽  -> 그 잎 패드(주황선) 연결 끊김
//   IN0, IN1 둘 다 엉뚱함       -> 흙 꼬치(파랑) 또는 2.5V 점 끊김
#include <SPI.h>

const uint8_t N = 3;
const uint8_t CS[N]   = {10, 9, 8};
const uint8_t DRDY[N] = {2, 3, 4};
SPISettings ads(1000000, MSBFIRST, SPI_MODE1);

void wreg(uint8_t cs, uint8_t r0, uint8_t r2) {
  SPI.beginTransaction(ads); digitalWrite(cs, LOW);
  SPI.transfer(0x40 | 3);                 // reg0부터 4개 쓰기
  SPI.transfer(r0);
  SPI.transfer(0x00);                      // 20SPS, 단발 변환
  SPI.transfer(r2);
  SPI.transfer(0x00);
  digitalWrite(cs, HIGH); SPI.endTransaction();
}

// 단발 측정. 실패하면 0x7FFFFFFF
long measure(uint8_t i, uint8_t r0, uint8_t r2) {
  wreg(CS[i], r0, r2);
  SPI.beginTransaction(ads); digitalWrite(CS[i], LOW); SPI.transfer(0x08); digitalWrite(CS[i], HIGH); SPI.endTransaction();
  unsigned long t0 = millis();
  while (digitalRead(DRDY[i]) == HIGH) { if (millis() - t0 > 300) return 0x7FFFFFFF; }
  SPI.beginTransaction(ads); digitalWrite(CS[i], LOW);
  long v = SPI.transfer(0xFF); v = (v << 8) | SPI.transfer(0xFF); v = (v << 8) | SPI.transfer(0xFF);
  digitalWrite(CS[i], HIGH); SPI.endTransaction();
  if (v & 0x800000) v |= 0xFF000000;
  return v;
}

const uint8_t REF_INT  = 0b00 << 6 | 0b01 << 4;  // 내부 2.048V
const uint8_t REF_AVDD = 0b11 << 6 | 0b01 << 4;  // 기준 = 전원(AVDD)

void setup() {
  Serial.begin(115200);
  delay(1500);
  for (uint8_t i = 0; i < N; i++) { pinMode(CS[i], OUTPUT); digitalWrite(CS[i], HIGH); pinMode(DRDY[i], INPUT); }
  SPI.begin();
  for (uint8_t i = 0; i < N; i++) {
    SPI.beginTransaction(ads); digitalWrite(CS[i], LOW); SPI.transfer(0x06); digitalWrite(CS[i], HIGH); SPI.endTransaction();
  }
  delay(10);
  Serial.println("# 화림 측정부 진단 시작 (단위 V, 정상: IN0·IN1 둘 다 약 2.5)");
}

void loop() {
  for (uint8_t i = 0; i < N; i++) {
    long a = measure(i, (0b1101 << 4) | 1, REF_INT);          // (AVDD-AVSS)/4
    if (a == 0x7FFFFFFF) { Serial.print("B"); Serial.print(i + 1); Serial.println(" 응답 없음"); continue; }
    float avdd = a * 2.048 / 8388608.0 * 4.0;
    long c0 = measure(i, (0b1000 << 4) | 1, REF_AVDD);        // IN0 - AVSS
    long c1 = measure(i, (0b1001 << 4) | 1, REF_AVDD);        // IN1 - AVSS
    float v0 = c0 * avdd / 8388608.0;
    float v1 = c1 * avdd / 8388608.0;
    Serial.print("B"); Serial.print(i + 1);
    Serial.print("  전원="); Serial.print(avdd, 2);
    Serial.print("  IN0="); Serial.print(v0, 3);
    Serial.print("  IN1="); Serial.print(v1, 3);
    Serial.print("  차이(mV)="); Serial.println((v0 - v1) * 1000.0, 1);
  }
  Serial.println("-");
  delay(500);
}
