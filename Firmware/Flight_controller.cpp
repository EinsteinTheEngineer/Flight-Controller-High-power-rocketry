
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BMP280.h>
#include <Adafruit_MPU6050.h>
#include <math.h>

#define I2C_SDA 21
#define I2C_SCL 22

#define SD_CS 5
#define SD_SCK 18
#define SD_MISO 19
#define SD_MOSI 23

#define MPU_INT 27

#define BMP_ADDRESS 0x76
#define MPU_ADDRESS 0x68

#define LOG_INTERVAL 50
#define FLUSH_INTERVAL 1000
#define SD_RETRY_INTERVAL 5000

Adafruit_BMP280 bmp;
Adafruit_MPU6050 mpu;

bool bmpReady = false;
bool mpuReady = false;
bool sdReady = false;

File logFile;

unsigned long lastLog = 0;
unsigned long lastFlush = 0;
unsigned long lastSDRetry = 0;

uint32_t sampleNumber = 0;

const char *filename = "/DATA.CSV";

bool initializeBMP() {
    if (!bmp.begin(BMP_ADDRESS)) {
        Serial.println("ERROR: BMP280 NOT DETECTED");
        return false;
    }

    bmp.setSampling(
        Adafruit_BMP280::MODE_NORMAL,
        Adafruit_BMP280::SAMPLING_X2,
        Adafruit_BMP280::SAMPLING_X16,
        Adafruit_BMP280::FILTER_X16,
        Adafruit_BMP280::STANDBY_MS_125
    );

    Serial.println("BMP280 INITIALIZED");
    return true;
}

bool initializeMPU() {
    if (!mpu.begin(MPU_ADDRESS, &Wire)) {
        Serial.println("ERROR: MPU6050 NOT DETECTED");
        return false;
    }

    mpu.setAccelerometerRange(MPU6050_RANGE_16_G);
    mpu.setGyroRange(MPU6050_RANGE_2000_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

    Serial.println("MPU6050 INITIALIZED");
    return true;
}

bool initializeSD() {
    SPI.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);

    if (!SD.begin(SD_CS, SPI, 10000000)) {
        Serial.println("ERROR: MICROSD NOT DETECTED");
        return false;
    }

    if (SD.cardType() == CARD_NONE) {
        Serial.println("ERROR: NO SD CARD");
        SD.end();
        return false;
    }

    bool newFile = !SD.exists(filename);

    logFile = SD.open(filename, FILE_APPEND);

    if (!logFile) {
        Serial.println("ERROR: CANNOT OPEN CSV FILE");
        SD.end();
        return false;
    }

    if (newFile) {
        logFile.println("Sample,Millis,Temperature_C,Pressure_hPa,Altitude_m,Accel_X,Accel_Y,Accel_Z,Gyro_X,Gyro_Y,Gyro_Z");
        logFile.flush();
    }

    Serial.println("MICROSD INITIALIZED");
    Serial.print("FILE: ");
    Serial.println(filename);

    return true;
}

bool validReading(float value) {
    return isfinite(value);
}

void printDiagnostics() {
    Serial.println();
    Serial.println("SYSTEM DIAGNOSTICS");
    Serial.print("BMP280: ");
    Serial.println(bmpReady ? "OK" : "FAILED");
    Serial.print("MPU6050: ");
    Serial.println(mpuReady ? "OK" : "FAILED");
    Serial.print("MICROSD: ");
    Serial.println(sdReady ? "OK" : "FAILED");
    Serial.println();
}

void setup() {
    Serial.begin(115200);

    delay(1000);

    Serial.println();
    Serial.println("ESP32 SENSOR DATA LOGGER");
    Serial.println("INITIALIZING");

    Wire.begin(I2C_SDA, I2C_SCL);
    Wire.setClock(100000);

    pinMode(MPU_INT, INPUT);

    bmpReady = initializeBMP();
    mpuReady = initializeMPU();
    sdReady = initializeSD();

    printDiagnostics();

    Serial.println("INITIALIZATION COMPLETE");
}

void loop() {
    unsigned long now = millis();

    if (!sdReady && now - lastSDRetry >= SD_RETRY_INTERVAL) {
        lastSDRetry = now;
        sdReady = initializeSD();
    }

    if (now - lastLog < LOG_INTERVAL) {
        return;
    }

    lastLog = now;

    if (!bmpReady || !mpuReady) {
        Serial.println("ERROR: SENSOR UNAVAILABLE");
        return;
    }

    float temperature = bmp.readTemperature();
    float pressure = bmp.readPressure() / 100.0f;
    float altitude = bmp.readAltitude(1013.25f);

    sensors_event_t acceleration;
    sensors_event_t gyro;
    sensors_event_t sensorTemperature;

    mpu.getEvent(
        &acceleration,
        &gyro,
        &sensorTemperature
    );

    float ax = acceleration.acceleration.x;
    float ay = acceleration.acceleration.y;
    float az = acceleration.acceleration.z;

    float gx = gyro.gyro.x;
    float gy = gyro.gyro.y;
    float gz = gyro.gyro.z;

    bool valid =
        validReading(temperature) &&
        validReading(pressure) &&
        validReading(altitude) &&
        validReading(ax) &&
        validReading(ay) &&
        validReading(az) &&
        validReading(gx) &&
        validReading(gy) &&
        validReading(gz) &&
        pressure > 0;

    if (!valid) {
        Serial.println("ERROR: INVALID SENSOR READING");
        return;
    }

    sampleNumber++;

    Serial.print("SAMPLE: ");
    Serial.print(sampleNumber);

    Serial.print(" | TEMP: ");
    Serial.print(temperature, 2);

    Serial.print(" C | PRESSURE: ");
    Serial.print(pressure, 2);

    Serial.print(" hPa | ALTITUDE: ");
    Serial.print(altitude, 2);

    Serial.print(" m | ACCEL: ");
    Serial.print(ax, 3);
    Serial.print(",");
    Serial.print(ay, 3);
    Serial.print(",");
    Serial.print(az, 3);

    Serial.print(" | GYRO: ");
    Serial.print(gx, 3);
    Serial.print(",");
    Serial.print(gy, 3);
    Serial.print(",");
    Serial.println(gz, 3);

    if (sdReady && logFile) {
        logFile.print(sampleNumber);
        logFile.print(",");
        logFile.print(now);
        logFile.print(",");
        logFile.print(temperature, 3);
        logFile.print(",");
        logFile.print(pressure, 3);
        logFile.print(",");
        logFile.print(altitude, 3);
        logFile.print(",");
        logFile.print(ax, 4);
        logFile.print(",");
        logFile.print(ay, 4);
        logFile.print(",");
        logFile.print(az, 4);
        logFile.print(",");
        logFile.print(gx, 5);
        logFile.print(",");
        logFile.print(gy, 5);
        logFile.print(",");
        logFile.println(gz, 5);
    }

    if (sdReady && now - lastFlush >= FLUSH_INTERVAL) {
        logFile.flush();
        lastFlush = now;

        if (!logFile) {
            Serial.println("ERROR: SD WRITE FAILURE");
            logFile.close();
            SD.end();
            sdReady = false;
        }
    }
}
