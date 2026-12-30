#include <Arduino.h>
#include <ClockDisplay.h>
#include <SensorQMI8658.hpp>
#include <Wire.h>
#include <math.h>

namespace {
TFT_eSPI tft;
TFT_eSprite frame(&tft);

struct Bubble {
  float x, y;
};

Bubble bubbles[9];

struct Fish;

struct Pellet {
  float x, y;
  bool active;
  const Fish *claimedBy;
};

Pellet pellets[12];
SensorQMI8658 imu;
TaskHandle_t aquariumTask;

constexpr int tankWidth = 240;
constexpr int tankHeight = 240;
constexpr uint32_t frameInterval = 40; // 25 frames per second.
constexpr float fishMargin = 24.0f;
constexpr float swimTop = 28.0f;
constexpr float swimBottom = 194.0f;

// The fish faces right. Each character maps to a color in its palette.
constexpr char fishPixels[][19] = {
  "........ss........",
  ".......sbbss......",
  "s.....sbbhbbss....",
  "bs...sbbbbhbbbss..",
  "bbs.ssbbbbbbWkbs..",
  ".sbsbbbbbbbbWkbbss",
  ".sbsbbbbbbbbbbbbbs",
  "bbs.ssbbbbbbbsbss.",
  "bs...ssbbbbsbss...",
  "s......sssss......",
  ".........ss.......",
};

struct Fish {
  float x, y;
  float vx, vy;
  float turnIn;
  int pixelSize;
  uint16_t body, shade, highlight;
};

Fish fish[] = {
  {54, 62, 32, 8, 3.0f, 2, 0xFD65, 0xC343, 0xFF59},
  {174, 106, -26, -9, 5.2f, 2, 0x3E5F, 0x2536, 0xB7FF},
  {104, 159, 21, -8, 4.1f, 1, 0xF3B7, 0xA96F, 0xFE1B},
  {195, 181, -19, 7, 3.6f, 1, 0xFEE6, 0xB503, 0xFFBC},
};

struct GrassClump {
  int x, y, height;
  float phase;
  uint16_t color;
};

const GrassClump grass[] = {
  {24, 229, 42, 0.1f, 0x2D90},
  {54, 224, 28, 1.4f, 0x452D},
  {118, 232, 32, 2.2f, 0x35CF},
  {181, 225, 38, 0.7f, 0x2C8F},
  {213, 233, 58, 1.8f, 0x3D2F},
};

uint32_t lastFrame;
float sceneTime = 0;
float sharkX = 54.0f;
float sharkVelocity = 24.0f;
bool frameReady = false;

void dropFood() {
  int dropped = 0;
  for (auto &pellet : pellets) {
    if (!pellet.active) {
      pellet = {float(45 + 36 * dropped + random(-10, 11)),
                float(-4 - 5 * dropped), true, nullptr};
      if (++dropped == 5) {
        break;
      }
    }
  }
  if (dropped > 0) {
    Serial.printf("Dropped %d pellets\n", dropped);
  }
}

// Run separately from drawing so a display transfer cannot hide a short tap.
void detectTaps(void *) {
  constexpr float tapThreshold = 0.25f; // g above the moving baseline.
  constexpr float quietThreshold = 0.10f;
  constexpr uint32_t cooldownMs = 450;
  constexpr uint32_t quietMs = 60;

  IMUdata baseline{};
  bool haveBaseline = false;
  bool ready = false;
  bool armed = false;
  uint32_t lastTap = millis();
  uint32_t lastMotion = lastTap;
  uint32_t lastSample = lastTap;

  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(2));
    IMUdata sample;
    if (!imu.getDataReady() || !imu.getAccelerometer(sample.x, sample.y, sample.z)) {
      continue;
    }
    const uint32_t now = millis();
    if (!haveBaseline) {
      const float magnitudeSquared = sample.x * sample.x + sample.y * sample.y +
                                     sample.z * sample.z;
      if (magnitudeSquared < 0.25f || magnitudeSquared > 2.25f) {
        continue;
      }
      baseline = sample;
      haveBaseline = true;
      lastTap = lastMotion = lastSample = now;
      continue;
    }

    const float dx = sample.x - baseline.x;
    const float dy = sample.y - baseline.y;
    const float dz = sample.z - baseline.z;
    const float motion = dx * dx + dy * dy + dz * dz;
    const uint32_t elapsed = now - lastSample;
    const float blend = elapsed / (50.0f + elapsed);
    baseline.x += dx * blend;
    baseline.y += dy * blend;
    baseline.z += dz * blend;
    lastSample = now;

    if (now - lastTap >= cooldownMs && now - lastMotion >= quietMs) {
      if (!ready) {
        Serial.println(F("Feeding tap ready"));
        ready = true;
      }
      armed = true;
    }
    if (armed && motion >= tapThreshold * tapThreshold) {
      xTaskNotifyGive(aquariumTask);
      armed = false;
      lastTap = now;
    }
    if (motion >= quietThreshold * quietThreshold) {
      lastMotion = now;
    }
  }
}

bool chaseFood(Fish &f, float dt) {
  Pellet *target = nullptr;
  float nearest = INFINITY;
  for (auto &pellet : pellets) {
    if (!pellet.active || pellet.y < 16) {
      continue;
    }
    const float distance = hypotf(pellet.x - f.x, pellet.y - f.y);
    // Stay with the same pellet until it is eaten.
    if (pellet.claimedBy == &f) {
      nearest = distance;
      target = &pellet;
      break;
    }
    if (pellet.claimedBy == nullptr && distance < nearest) {
      nearest = distance;
      target = &pellet;
    }
  }
  if (target == nullptr) {
    return false;
  }

  target->claimedBy = &f;
  const float dx = target->x - f.x;
  const float dy = target->y - f.y;
  if (fabsf(dx) > 1.0f) {
    f.vx = copysignf(fabsf(f.vx), dx);
  }
  const float mouthX = f.x + (f.vx > 0 ? 7 : -7) * f.pixelSize;
  if (hypotf(target->x - mouthX, dy) < 5.0f || nearest < 4.0f) {
    target->active = false;
    target->claimedBy = nullptr;
    return true;
  }

  const float step = min(1.0f, 53.0f * dt / nearest);
  f.x += dx * step;
  f.y += dy * step;
  return true;
}

void swim(Fish &f, float dt) {
  if (chaseFood(f, dt)) {
    return;
  }
  f.turnIn -= dt;
  if (f.turnIn <= 0) {
    f.vx = -f.vx;
    f.vy = random(-12, 13);
    f.turnIn = random(3000, 7200) / 1000.0f;
  }

  f.x += f.vx * dt;
  f.y += f.vy * dt;
  if (f.x < fishMargin || f.x > tankWidth - fishMargin) {
    f.x = constrain(f.x, fishMargin, tankWidth - fishMargin);
    f.vx = -f.vx;
    f.turnIn = random(3000, 7200) / 1000.0f;
  }
  if (f.y < swimTop || f.y > swimBottom) {
    f.y = constrain(f.y, swimTop, swimBottom);
    f.vy = -f.vy;
  }
}

void drawFish(const Fish &f, float phase) {
  constexpr int spriteWidth = sizeof(fishPixels[0]) - 1;
  constexpr int spriteHeight = sizeof(fishPixels) / sizeof(fishPixels[0]);
  const int x = f.x - spriteWidth * f.pixelSize / 2;
  const int y = f.y + 3 * sinf(phase) - spriteHeight * f.pixelSize / 2;
  const int tailOffset = sinf(phase * 7) > 0 ? 1 : 0;

  for (int row = 0; row < spriteHeight; ++row) {
    for (int col = 0; col < spriteWidth; ++col) {
      uint16_t color;
      switch (fishPixels[row][col]) {
        case 's': color = f.shade; break;
        case 'b': color = f.body; break;
        case 'h': color = f.highlight; break;
        case 'W': color = TFT_WHITE; break;
        case 'k': color = TFT_BLACK; break;
        default: continue;
      }
      const int animatedCol = col < 3 ? col + tailOffset : col;
      const int facingCol = f.vx > 0 ? animatedCol : spriteWidth - 1 - animatedCol;
      frame.fillRect(x + facingCol * f.pixelSize, y + row * f.pixelSize,
                     f.pixelSize, f.pixelSize, color);
    }
  }
}

void drawShark(float dt) {
  sharkX += sharkVelocity * dt;
  constexpr float margin = 42.0f;
  if (sharkX < margin || sharkX > tankWidth - margin) {
    sharkX = constrain(sharkX, margin, tankWidth - margin);
    sharkVelocity = -sharkVelocity;
  }

  const int centerY = 44 + 10 * sinf(sceneTime * 0.7f);
  const int direction = sharkVelocity > 0 ? 1 : -1;
  const int tailSwing = 4 * sinf(sceneTime * 8.0f);
  const auto x = [direction](int offset) {
    return int(sharkX) + direction * offset;
  };
  constexpr uint16_t back = 0x6598;
  constexpr uint16_t shade = 0x3BF2;
  constexpr uint16_t belly = 0xC6DC;

  // Forked tail, dorsal fin, and the fin beneath the body.
  frame.fillTriangle(x(-23), centerY, x(-40), centerY - 13 + tailSwing,
                     x(-34), centerY + tailSwing, shade);
  frame.fillTriangle(x(-23), centerY, x(-34), centerY + tailSwing,
                     x(-40), centerY + 10 + tailSwing, back);
  frame.fillTriangle(x(-13), centerY - 5, x(-8), centerY - 19,
                     x(5), centerY - 5, back);
  frame.fillTriangle(x(-7), centerY + 4, x(-14), centerY + 14,
                     x(8), centerY + 5, shade);

  // Tapered body and pale lower jaw.
  frame.fillTriangle(x(-28), centerY, x(-11), centerY - 7,
                     x(-11), centerY + 6, back);
  frame.fillEllipse(x(3), centerY, 24, 8, back);
  frame.fillTriangle(x(17), centerY - 6, x(33), centerY - 1,
                     x(17), centerY + 6, back);
  frame.fillEllipse(x(7), centerY + 4, 16, 3, belly);
  frame.drawLine(x(22), centerY + 3, x(28), centerY + 1, shade);
  frame.fillCircle(x(22), centerY - 2, 2, TFT_BLACK);
  frame.drawPixel(x(22), centerY - 3, TFT_WHITE);
  for (int gill = 9; gill <= 15; gill += 3) {
    frame.drawLine(x(gill), centerY, x(gill - 1), centerY + 3, shade);
  }
}

void drawGrass(const GrassClump &clump) {
  for (int blade = -2; blade <= 2; ++blade) {
    const int height = clump.height - 6 * abs(blade);
    const float bend = blade * 6 + 8 * sinf(sceneTime * 1.7f + clump.phase + blade * 0.4f);
    int x = clump.x + blade * 2;
    int y = clump.y;
    for (int segment = 1; segment <= 5; ++segment) {
      const float t = segment / 5.0f;
      const int nextX = clump.x + blade * 2 + bend * t * t;
      const int nextY = clump.y - height * t;
      frame.drawLine(x, y, nextX, nextY, clump.color);
      if (segment < 5) {
        frame.drawLine(x + 1, y, nextX + 1, nextY, clump.color);
      }
      x = nextX;
      y = nextY;
    }
  }
}

void sinkPellets(float dt) {
  for (auto &pellet : pellets) {
    if (pellet.active) {
      pellet.y = min(swimBottom, pellet.y + 34.0f * dt);
    }
  }
}

void drawPellets() {
  for (const auto &pellet : pellets) {
    if (pellet.active) {
      frame.fillCircle(pellet.x, pellet.y, 3, 0xDC44);
      frame.drawPixel(pellet.x - 1, pellet.y - 1, 0xFF17);
    }
  }
}

void drawBubbles(float dt) {
  for (unsigned i = 0; i < sizeof(bubbles) / sizeof(bubbles[0]); ++i) {
    auto &bubble = bubbles[i];
    const int radius = 2 + i % 3;
    const float step = (12 + i % 3) * dt;
    bubble.y -= step;

    if (bubble.y < -radius) {
      bubble.x = random(radius, tankWidth - radius);
      bubble.y = tankHeight + radius;
    }

    frame.drawCircle(bubble.x, bubble.y, radius, 0x5CFA);
  }
}
} // namespace

void setup() {
  Serial.begin(115200);
  initializeDisplay(tft);
  frameReady = frame.createSprite(tankWidth, tankHeight) != nullptr;
  if (!frameReady) {
    Serial.println(F("Could not allocate aquarium frame buffer"));
    tft.fillScreen(TFT_BLACK);
    return;
  }
  randomSeed(esp_random());
  for (unsigned i = 0; i < sizeof(bubbles) / sizeof(bubbles[0]); ++i) {
    bubbles[i] = {float(29 + (i * 43) % 183), float(tankHeight - (i * 23) % tankHeight)};
  }

  const bool imuReady = imu.begin(Wire, QMI8658_L_SLAVE_ADDRESS, 47, 48) &&
             imu.configAccelerometer(SensorQMI8658::ACC_RANGE_4G,
                                     SensorQMI8658::ACC_ODR_250Hz,
                                     SensorQMI8658::LPF_OFF) == 0 &&
             imu.enableAccelerometer();
  aquariumTask = xTaskGetCurrentTaskHandle();
  if (!imuReady ||
      xTaskCreatePinnedToCore(detectTaps, "aquariumTap", 3072, nullptr, 2,
                              nullptr, 0) != pdPASS) {
    Serial.println(F("Tap feeding unavailable"));
  }
  lastFrame = millis() - frameInterval;
  Serial.println(F("Aquarium started"));
}

void loop() {
  if (!frameReady) {
    delay(1000);
    return;
  }
  const uint32_t now = millis();
  const uint32_t elapsed = now - lastFrame;
  if (elapsed < frameInterval) {
    delay(1);
    return;
  }
  lastFrame = now;
  const float dt = min(elapsed, uint32_t(100)) / 1000.0f;
  sceneTime += dt;

  if (ulTaskNotifyTake(pdTRUE, 0) > 0) {
    dropFood();
  }
  sinkPellets(dt);
  frame.fillSprite(TFT_BLACK); // Black blends away in the prism.
  drawBubbles(dt);
  drawShark(dt);
  for (const auto &clump : grass) {
    drawGrass(clump);
  }
  float phase = sceneTime * 2.0f;
  for (auto &f : fish) {
    swim(f, dt);
    drawFish(f, phase);
    phase += 1.6f;
  }
  drawPellets();
  frame.pushSprite(0, 0);
}
