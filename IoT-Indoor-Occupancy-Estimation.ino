/*

    Author: Mays Aslheikh
    Group: 22 

 */

////////////////////////////////////////////////////////////////////////////////
#include <bluefruit.h>
// Includes
#include <Arduino.h>
#include <LbmWm1110.hpp>
#include <Lbmx.hpp>
#include<CayenneLPP.h>
#include <Adafruit_TinyUSB.h> // for Serial
#include <Arduino.h>
#include <SensirionI2CSht4x.h>
#include <Wire.h>
#include "Ultrasonic.h"

CayenneLPP lpp(51);
SensirionI2CSht4x sht4x;
Ultrasonic ultrasonic(D0);
Ultrasonic ultrasonic2(D2);

bool triggered = false;
bool triggered1 = false;
// SCD4x
const int16_t SCD_ADDRESS = 0x62;

const long ditanceCrossing = 50;
#define RSSI_THRESHOLD -53

// Configuration
#define SCAN_DURATION 10       // Report every 10 seconds
#define RESET_INTERVAL 120     // Clear device memory every 120 seconds
#define MAX_DEVICES 40         // Maximum devices to track
#define SCAN_INTERVAL 100      // 100ms (in 0.625ms units)
#define SCAN_WINDOW 50        // 50ms (in 0.625ms units)
#define BLE_SCAN_INTERVAL_MS 100  // Scan every 100ms

// Phone detection parameters
const uint16_t PHONE_APPEARANCE = 0x0340;  // Standard BLE appearance for phones
const uint16_t WATCH_APPEARANCE = 0x03C1;  // Standard BLE appearance for watches
const uint16_t APPLE_MANUFACTURER_ID = 0x004C;  // Apple's company identifier

const char* PHONE_KEYWORDS[] = {
  "iPhone", "Android", "Pixel", "Samsung", 
  "Galaxy", "Xiaomi", "Huawei", "OnePlus",
  "Sony", "Nokia", "Motorola", "LG", "HTC", "Google", "Phone"
};
const int PHONE_KEYWORD_COUNT = 15;

const char* WATCH_KEYWORDS[] = {
  "Watch", "Garmin", "Fitbit", "Galaxy Watch", "Wear", "Fossil", "Amazfit"
};
const int WATCH_KEYWORD_COUNT = 7;

// Manufacturer IDs for common watch brands
const uint16_t WATCH_MANUFACTURERS[] = {
  0x004C, // Apple
  0x0075, // Samsung
  0x0394, // Huawei
  0x006B  // Garmin
};
const int WATCH_MANUFACTURER_COUNT = 4;

// Device tracking structure
struct DeviceRecord {
  char mac[18];               // MAC address string
  uint32_t lastSeen;          // Last detection timestamp
  uint8_t deviceType;         // 0=Unknown, 1=Phone, 2=Beacon, 3=Watch, 4=Headphones
};
DeviceRecord knownDevices[MAX_DEVICES];

// Volatile counters for interrupt-safe access
volatile uint32_t deviceCount = 0;
volatile uint32_t phoneCount = 0;
volatile uint32_t watchCount = 0;
volatile uint32_t nonPhoneCount = 0;
volatile bool newDataAvailable = false;
unsigned long currentMillisTriggered = millis();
unsigned long currentMillisTriggered1 = millis();

// Timing variables
uint32_t lastReportTime = 0;
uint32_t lastResetTime = 0;
SoftwareTimer bleTimer;  // BLE scanning timer

SoftwareTimer timer;
SoftwareTimer timer2;

long RangeInCentimeters = 0;
long RangeInCentimeters2 = 0;
long below40Count = 0;

//unsigned long below40Count = 0;
unsigned long below40Count2 = 0;
bool wasBelow40 = false;
bool wasBelow402 = false;

void UltraSonicMeasure(void *argument) {
  RangeInCentimeters2 = ultrasonic2.MeasureInCentimeters();
  RangeInCentimeters = ultrasonic.MeasureInCentimeters();

  if ((millis() - currentMillisTriggered1)>2000) triggered1 = false;
  if ((millis() - currentMillisTriggered)>2000) triggered = false;

  if (RangeInCentimeters2 < ditanceCrossing && RangeInCentimeters2 >0 ) {
    if (!wasBelow402) {
      //below40Count2++;          // We crossed into < 40 cm zone
      wasBelow402 = true;       // Update state
      if (triggered){
        below40Count = below40Count - 1;
        triggered = false;
      }
      else{
        triggered1 = true;
        currentMillisTriggered1 = millis();
      }
    }
  } else {
    wasBelow402 = false;        // We're back above or equal to 40 cm
  }

  if (RangeInCentimeters < ditanceCrossing &&RangeInCentimeters >0) {
    if (!wasBelow40) {
                // We crossed into < 40 cm zone
      wasBelow40 = true;       // Update state
      if (triggered1){
        below40Count++;
        triggered1 = false;
      }
      else{
        triggered = true;
        currentMillisTriggered = millis();

      }
    }
  } else {
    wasBelow40 = false;        // We're back above or equal to 40 cm
  }
  //Serial.print("reading1: ");
  //Serial.print(RangeInCentimeters);
  //Serial.print(" , reading2: ");
  //Serial.print(RangeInCentimeters2);
  //Serial.print(" , count: ");
  //Serial.println(below40Count);

    if (below40Count <0) below40Count = 0;


}




////////////////////////////////////////////////////////////////////////////////
// Types

enum class StateType
{
    Startup,
    Joining,
    Joined,
    Failed,
};

////////////////////////////////////////////////////////////////////////////////
// Constants
// TTN keys in SWM array format
static constexpr smtc_modem_region_t REGION = SMTC_MODEM_REGION_EU_868;
static const uint8_t DEV_EUI[8]  = //;
static const uint8_t JOIN_EUI[8] = //;
static const uint8_t APP_KEY[16] = //;

static constexpr uint32_t FIRST_UPLINK_DELAY = 15;  // [sec.]
static constexpr uint32_t UPLINK_PERIOD = 15;       // [sec.]
static constexpr uint8_t UPLINK_FPORT = 66;

static constexpr uint32_t EXECUTION_PERIOD = 50;    // [msec.]
static uint32_t counter = 0;
////////////////////////////////////////////////////////////////////////////////
// Variables

static LbmWm1110& lbmWm1110 = LbmWm1110::getInstance();
static StateType state = StateType::Startup;

////////////////////////////////////////////////////////////////////////////////
// MyLbmxEventHandlers

class MyLbmxEventHandlers : public LbmxEventHandlers
{
protected:
    void reset(const LbmxEvent& event) override;
    void joined(const LbmxEvent& event) override;
    void joinFail(const LbmxEvent& event) override;
    void alarm(const LbmxEvent& event) override;

};

void MyLbmxEventHandlers::reset(const LbmxEvent& event)
{
    if (LbmxEngine::setRegion(REGION) != SMTC_MODEM_RC_OK) abort();
    if (LbmxEngine::setOTAA(DEV_EUI, JOIN_EUI, APP_KEY) != SMTC_MODEM_RC_OK) abort();

    printf("Join the LoRaWAN network.\n");
    if (LbmxEngine::joinNetwork() != SMTC_MODEM_RC_OK) abort();

    state = StateType::Joining;
}

void MyLbmxEventHandlers::joined(const LbmxEvent& event)
{
    state = StateType::Joined;
    printf("Start the alarm event.\n");
    if (LbmxEngine::startAlarm(FIRST_UPLINK_DELAY) != SMTC_MODEM_RC_OK) abort();
}

void MyLbmxEventHandlers::joinFail(const LbmxEvent& event)
{
    state = StateType::Failed;
}
uint16_t error;
char errorMessage[256];

void OnBoardTempAndRelativeHumidity(){ 
    float temperature;
    float humidity;
    error = sht4x.measureHighPrecision(temperature, humidity);
    if (error){
        printf("Error in onboard sensor");
    }else{
        lpp.addTemperature(1, temperature);
        lpp.addRelativeHumidity(2, humidity);
    }
}

void CO2andTempAndRelativeHumidity(){
    float co2, temperature, humidity;
    uint8_t data[12], counter;
    uint32_t co2_int;

    Wire.requestFrom(SCD_ADDRESS, 12);
    counter = 0;
    while (Wire.available()) {
        data[counter++] = Wire.read();
    }

    // Floating point conversion according to datasheet
    co2 = (float)((uint16_t)data[0] << 8 | data[1]);
    co2_int = (uint32_t) co2;
    temperature = -45 + 175 * (float)((uint16_t)data[3] << 8 | data[4]) / 65536;
    humidity = 100 * (float)((uint16_t)data[6] << 8 | data[7]) / 65536;
    
    lpp.addTemperature(3, temperature);
    lpp.addRelativeHumidity(4, humidity);
    lpp.addTemperature(5, co2);
    //lpp.addConcentration(5,co2);

}

void Ultrasonic(){
    if (below40Count <0) below40Count = 0;
    lpp.addAnalogOutput(6, (float) below40Count);
    //lpp.addSwitch(6, below40Count);
    //below40Count = 0;
}

void BLEcounter(){
    lpp.addAnalogOutput(7, (float) phoneCount);
    //lpp.addSwitch(7, phoneCount);

    resetDeviceMemory();
}

void MyLbmxEventHandlers::alarm(const LbmxEvent& event)
{
    //Bluefruit.Scanner.resume();
    printf("Send the uplink message.\n");
    lpp.reset();

    OnBoardTempAndRelativeHumidity();
    CO2andTempAndRelativeHumidity();
    Ultrasonic();
    BLEcounter();
    //Serial.print(lpp.getSize());
    bool confirmed = false;

    if (LbmxEngine::requestUplink(UPLINK_FPORT, &confirmed, lpp.getBuffer(), lpp.getSize()) != SMTC_MODEM_RC_OK)
    {

    printf("Join the LoRaWAN network.\n");
    if (LbmxEngine::joinNetwork() != SMTC_MODEM_RC_OK) abort();

        state = StateType::Joining;

        abort();
    } 
    //if (LbmxEngine::requestUplink(UPLINK_FPORT, confirmed, lpp.getBuffer(), lpp.getSize()) != SMTC_MODEM_RC_OK) abort();
    //if (LbmxEngine::requestUplink(UPLINK_FPORT, confirmed, lpp.getBuffer(), lpp.getSize()) != SMTC_MODEM_RC_OK) abort();
    //Serial.println(confirmed);


    if (LbmxEngine::startAlarm(UPLINK_PERIOD) != SMTC_MODEM_RC_OK) abort();
    bleTimer.start();
}

////////////////////////////////////////////////////////////////////////////////
// ModemEventHandler

static void ModemEventHandler()
{
    static LbmxEvent event;
    static MyLbmxEventHandlers handlers;

    while (event.fetch())
    {
        printf("----- %s -----\n", event.getEventString().c_str());

        handlers.invoke(event);
    }
}

// BLE Scanning Functions
void startBLEScan(TimerHandle_t xTimer) {
    if (!Bluefruit.Scanner.isRunning()) {
        Bluefruit.Scanner.start(0);
    }
}

void scanCallback(ble_gap_evt_adv_report_t* report) {
    
    
    char macStr[18];
    sprintf(macStr, "%02X:%02X:%02X:%02X:%02X:%02X",
            report->peer_addr.addr[5], report->peer_addr.addr[4],
            report->peer_addr.addr[3], report->peer_addr.addr[2],
            report->peer_addr.addr[1], report->peer_addr.addr[0]);

    // Skip if device is already known
    if (findDevice(macStr)) {
        knownDevices[findDeviceIndex(macStr)].lastSeen = millis();
        Bluefruit.Scanner.resume();
        return;
    }

    // Process new device
    if (deviceCount < MAX_DEVICES) {
        uint8_t devType = detectDeviceType(report);
        bool isPhone = (devType == 1);
        bool isWatch = (devType == 3);
        
        // Add to known devices
        strcpy(knownDevices[deviceCount].mac, macStr);
        knownDevices[deviceCount].lastSeen = millis();
        knownDevices[deviceCount].deviceType = devType;
        deviceCount++;
        
        // Update counts
        if (isPhone) {
            phoneCount++;
            Serial.print("[PHONE] Detected: ");
            Serial.println(macStr);
        } else if (isWatch) {
            watchCount++;
            Serial.print("[WATCH] Detected: ");
            Serial.println(macStr);
        } else {
            nonPhoneCount++;
            Serial.print("[DEVICE] Detected: ");
            Serial.println(macStr);
        }
        
        newDataAvailable = true;
    }
    
    Bluefruit.Scanner.resume();
}

uint8_t detectDeviceType(ble_gap_evt_adv_report_t* report) {
    uint8_t buffer[32];
    uint8_t len = 0;
    
    // 1. Check Appearance value
    len = Bluefruit.Scanner.parseReportByType(report, BLE_GAP_AD_TYPE_APPEARANCE, buffer, sizeof(buffer));
    if (len >= 2) {
        uint16_t appearance = (buffer[1] << 8) | buffer[0];
        if (appearance == PHONE_APPEARANCE) return 1;  // Phone
        if (appearance == WATCH_APPEARANCE) return 3;  // Watch
        if (appearance == 0x0342) return 2;            // Beacon
        if (appearance == 0x01C4) return 4;            // Headphones
    }
    
    // 2. Check Device Name
    len = Bluefruit.Scanner.parseReportByType(report, BLE_GAP_AD_TYPE_COMPLETE_LOCAL_NAME, buffer, sizeof(buffer));
    if (len == 0) {
        len = Bluefruit.Scanner.parseReportByType(report, BLE_GAP_AD_TYPE_SHORT_LOCAL_NAME, buffer, sizeof(buffer));
    }
    
    if (len > 0) {
        buffer[len] = '\0';  // Null-terminate
        String deviceName = (char*)buffer;
        deviceName.toLowerCase();
        
        // Watch detection by name (before phone detection)
        for (int i = 0; i < WATCH_KEYWORD_COUNT; i++) {
            String keyword = String(WATCH_KEYWORDS[i]);
            keyword.toLowerCase();
            if (deviceName.indexOf(keyword) >= 0) {
                return 3;  // Watch
            }
        }
        
        // Phone detection by name
        for (int i = 0; i < PHONE_KEYWORD_COUNT; i++) {
            String keyword = String(PHONE_KEYWORDS[i]);
            keyword.toLowerCase();
            if (deviceName.indexOf(keyword) >= 0) {
                return 1;  // Phone
            }
        }
    }
    
    // 3. Apple-specific detection
    len = Bluefruit.Scanner.parseReportByType(report, BLE_GAP_AD_TYPE_MANUFACTURER_SPECIFIC_DATA, buffer, sizeof(buffer));
    if (len >= 2) {
        uint16_t mfr_id = (buffer[1] << 8) | buffer[0];  // Little-endian
        
        // Apple devices (iPhones, Watches, AirPods, etc.)
        if (mfr_id == APPLE_MANUFACTURER_ID) {
            // Check for Apple Watch specific patterns
            if (len >= 4) {
                // Apple Watch often has specific data patterns
                uint8_t type = buffer[2];
                uint8_t length = buffer[3];
                
                // Common Apple Watch patterns
                if (type == 0x02 && length == 0x15) return 3;  // iBeacon pattern
                if (type == 0x10 && length == 0x05) return 3;  // Continuity pattern
                
                // Apple Watch Series 5+ pattern
                if (type == 0x0E && length == 0x02) return 3;
            }
            return 1;  // Default to phone for other Apple devices
        }
        
        // Check for other watch manufacturers
        for (int i = 0; i < WATCH_MANUFACTURER_COUNT; i++) {
            if (mfr_id == WATCH_MANUFACTURERS[i]) {
                return 3;  // Watch
            }
        }
    }
    
    // 4. Check for common watch services
    len = Bluefruit.Scanner.parseReportByType(report, BLE_GAP_AD_TYPE_16BIT_SERVICE_UUID_COMPLETE, buffer, sizeof(buffer));
    if (len > 0) {
        // Common watch services
        for (uint8_t i = 0; i < len; i += 2) {
            uint16_t service_id = (buffer[i+1] << 8) | buffer[i];
            if (service_id == 0x180D ||  // Heart Rate
                service_id == 0x1816 ||  // Cycling Speed and Cadence
                service_id == 0x1814 ||  // Running Speed and Cadence
                service_id == 0x180F) {  // Battery Service
                return 3;  // Watch
            }
        }
    }
    
    return 0;  // Unknown/Other
}

bool findDevice(const char* mac) {
    for (int i = 0; i < deviceCount; i++) {
        if (strcmp(knownDevices[i].mac, mac) == 0) {
            return true;
        }
    }
    return false;
}

int findDeviceIndex(const char* mac) {
    for (int i = 0; i < deviceCount; i++) {
        if (strcmp(knownDevices[i].mac, mac) == 0) {
            return i;
        }
    }
    return -1;
}

void resetDeviceMemory() {
    // Reset all counters and device memory
    deviceCount = 0;
    phoneCount = 0;
    watchCount = 0;
    nonPhoneCount = 0;
    memset(knownDevices, 0, sizeof(knownDevices));
    
    Serial.println("[SYSTEM] Device memory reset");
}

void printCurrentCounts() {
    // Capture counts safely
    uint32_t currentPhones = phoneCount;
    uint32_t currentWatches = watchCount;
    uint32_t currentNonPhones = nonPhoneCount;
    uint32_t currentTotal = deviceCount;
    
    Serial.println("\n=== CURRENT COUNTS ===");
    Serial.print("Total devices: ");
    Serial.println(currentTotal);
    Serial.print("Phones detected: ");
    Serial.println(currentPhones);
    Serial.print("Watches detected: ");
    Serial.println(currentWatches);
    Serial.print("Other devices: ");
    Serial.println(currentNonPhones);
    
    // Breakdown by device type
    int typeCount[5] = {0};  // 0=Unknown, 1=Phone, 2=Beacon, 3=Watch, 4=Headphones
    for (int i = 0; i < deviceCount; i++) {
        if (knownDevices[i].deviceType < 5) {
            typeCount[knownDevices[i].deviceType]++;
        }
    }
    
    Serial.println("\nDevice Type Breakdown:");
    Serial.print("Phones:      ");
    Serial.println(typeCount[1]);
    Serial.print("Watches:     ");
    Serial.println(typeCount[3]);
    Serial.print("Beacons/Tags: ");
    Serial.println(typeCount[2]);
    Serial.print("Headphones:  ");
    Serial.println(typeCount[4]);
    Serial.print("Other:       ");
    Serial.println(typeCount[0]);
    Serial.println("======================");
}

////////////////////////////////////////////////////////////////////////////////
// setup and loop
unsigned long previousMillis = millis();
void setup()
{
    delay(1000);
    Serial.begin(115200);
    printf("\n---------- STARTUP ----------\n");
    Wire.begin();
    // Initialize Bluefruit
    Bluefruit.begin();
    Bluefruit.setName("WM1110_Counter");
    Bluefruit.setTxPower(-4);    // Lower power consumption
    
    // Configure BLE scanner
    Bluefruit.Scanner.setInterval(SCAN_INTERVAL, SCAN_WINDOW);
    Bluefruit.Scanner.setRxCallback(scanCallback);
    Bluefruit.Scanner.useActiveScan(true);
    Bluefruit.Scanner.restartOnDisconnect(true);
    Bluefruit.Scanner.filterRssi(RSSI_THRESHOLD);
    // Setup BLE timer for periodic scanning
    bleTimer.begin(BLE_SCAN_INTERVAL_MS, startBLEScan);
    bleTimer.start();


    lastResetTime = millis();

    uint16_t error;
    char errorMessage[256];

    sht4x.begin(Wire);

    uint32_t serialNumber;
    error = sht4x.serialNumber(serialNumber);
    if (error) {
        Serial.print("Error trying to execute serialNumber(): ");
        errorToString(error, errorMessage, 256);
        Serial.println(errorMessage);
    } else {
        Serial.print("Serial Number: ");
        Serial.println(serialNumber);
    }
    
    Wire.beginTransmission(SCD_ADDRESS);
    Wire.write(0x21);
    Wire.write(0xb1);
    Wire.endTransmission();

    lbmWm1110.begin();
    LbmxEngine::begin(lbmWm1110.getRadio(), ModemEventHandler);

    LbmxEngine::printVersions(lbmWm1110.getRadio());
    timer.begin(50, UltraSonicMeasure);  // 100 ms period
    //timer2.begin(100, UltraSonicMeasure2);  // 100 ms period

    timer.start();
    //timer2.begin(100, );
    //timer2.start();
    
}

void loop()
{       //delay(1000);
    unsigned long currentMillis = millis();

    if (currentMillis - previousMillis >= 1000*60*5) {
        previousMillis = currentMillis;

        // Your command to run every x seconds
        Serial.println("Timer triggered. Command executed.");
        LbmxEngine::begin(lbmWm1110.getRadio(), ModemEventHandler);
    }

    
    // Handle LoRaWAN state machine
    switch (state)
    {
    case StateType::Startup:
        ledOff(LED_BUILTIN);
        break;
    case StateType::Joining:
        if (millis() % 1000 < 200) ledOn(LED_BUILTIN); else ledOff(LED_BUILTIN);
        break;
    case StateType::Joined:
        ledOn(LED_BUILTIN);

        break;
    case StateType::Failed:
        if (millis() % 400 < 200) ledOn(LED_BUILTIN); else ledOff(LED_BUILTIN);
        break;
    }

    // Process LoRaWAN work in small chunks
    bleTimer.stop();
    const uint32_t sleepTime = LbmxEngine::doWork();
    delay(min(sleepTime,EXECUTION_PERIOD));
    //const uint32_t chunkSize = 10;  // 10ms chunks
    
    //if (sleepTime > 0) {
    //    for (uint32_t i = 0; i < sleepTime; i += chunkSize) {
      //      const uint32_t delayTime = min(chunkSize, sleepTime - i);
    //        delay(delayTime);
    //    }
    //} else {
    //    delay(1);  // Minimal delay when no sleep needed
    //}

}