#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <Ticker.h>
#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

#define product_id "f9Y7QNy2dY"
#define device_id "ble_receiver"
#define token "version=2018-10-31&res=products%2Ff9Y7QNy2dY%2Fdevices%2Fble_receiver&et=1797741087&method=md5&sign=nZNkXQxV%2Br%2B%2F9WHu0%2BJ4GA%3D%3D"

const char* ssid = "1+";
const char* password = "87654321";

const char* mqtt_server = "mqtts.heclouds.com";
const int mqtt_port = 1883;

#define ONENET_TOPIC_PROP_POST "$sys/" product_id "/" device_id "/thing/property/post"
#define ONENET_TOPIC_PROP_SET "$sys/" product_id "/" device_id "/thing/property/set"
#define ONENET_TOPIC_PROP_POST_REPLY "$sys/" product_id "/" device_id "/thing/property/post/reply"
#define ONENET_TOPIC_PROP_SET_REPLY "$sys/" product_id "/" device_id "/thing/property/set_reply"
#define ONENET_TOPIC_PROP_FORMAT "{\"id\":\"%u\",\"version\":\"1.0\",\"params\":%s}"
int postMsgId = 0;

uint8_t heart_rate = 0;
float temperature = 0.0;
uint8_t humidity = 0;
uint8_t blood_oxygen = 0;
float acc_total = 0.0;
int sports_mark = 0;
float acc_avg = 0.0;
float acc_var = 0.0;
float acc_max = 0.0;
String pig_id = "";
String stall_id = "";
bool hasNewData = false;

WiFiClient espClient;
PubSubClient client(espClient);
Ticker ticker;

#define PIN_LED_1 12
#define PIN_LED_2 13

#define NUS_SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_TX_CHARACTERISTIC_UUID "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define NUS_RX_CHARACTERISTIC_UUID "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

static BLEUUID serviceUUID(NUS_SERVICE_UUID);
static BLEUUID txUUID(NUS_TX_CHARACTERISTIC_UUID);
static BLEUUID rxUUID(NUS_RX_CHARACTERISTIC_UUID);

static boolean doConnect = false;
static boolean connected = false;
static BLEAddress *pServerAddress = nullptr;
static BLERemoteCharacteristic* pTxCharacteristic = nullptr;
static BLERemoteCharacteristic* pRxCharacteristic = nullptr;
static BLEClient* pClient = nullptr;

void LED_init()
{
  pinMode(PIN_LED_1, OUTPUT);
  pinMode(PIN_LED_2, OUTPUT);
}

void light_on()
{
  digitalWrite(PIN_LED_1, HIGH);
  digitalWrite(PIN_LED_2, HIGH);
}

void light_off()
{
  digitalWrite(PIN_LED_1, LOW);
  digitalWrite(PIN_LED_2, LOW);
}

class MyClientCallback : public BLEClientCallbacks {
  void onConnect(BLEClient* pclient) {
    Serial.println("onConnect callback");
  }

  void onDisconnect(BLEClient* pclient) {
    connected = false;
    doConnect = false;
    Serial.println("Disconnected from nRF51822!");
    light_off();
  }
};

class MyAdvertisedDeviceCallbacks: public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice advertisedDevice) {
    std::string name = advertisedDevice.getName();
    if (name.length() > 0) {
      Serial.print("Device: ");
      Serial.println(name.c_str());
    }

    if (advertisedDevice.haveName() && name.find("nRF51822") != std::string::npos) {
      Serial.print("Found nRF51822 device: ");
      Serial.println(advertisedDevice.toString().c_str());

      advertisedDevice.getScan()->stop();

      pServerAddress = new BLEAddress(advertisedDevice.getAddress());
      doConnect = true;
    }
  }
};

void parseAndUploadData(uint8_t* pData, size_t length) {
  Serial.print("Received: ");
  for (int i = 0; i < length; i++) {
    Serial.print((char)pData[i]);
  }
  Serial.println();

  // 将数据转换为字符串
  String dataStr = "";
  for (int i = 0; i < length; i++) {
    dataStr += (char)pData[i];
  }

  // 解析猪ID
  int pidIndex = dataStr.indexOf("PID:");
  if (pidIndex != -1) {
    int pidStart = pidIndex + 4;
    int pidEnd = dataStr.indexOf(" ", pidStart);
    if (pidEnd == -1) pidEnd = dataStr.length();
    
    pig_id = dataStr.substring(pidStart, pidEnd);
    Serial.printf("Parsed pig_id: %s\n", pig_id.c_str());
  }

  // 解析栏位ID
  int sidIndex = dataStr.indexOf("SID:");
  if (sidIndex != -1) {
    int sidStart = sidIndex + 4; // 跳过"SID:"
    int sidEnd = dataStr.indexOf(" ", sidStart);
    if (sidEnd == -1) sidEnd = dataStr.length();
    
    stall_id = dataStr.substring(sidStart, sidEnd);
    Serial.printf("Parsed stall_id: %s\n", stall_id.c_str());
  }

  // 解析NTC温度数据
  int ntcIndex = dataStr.indexOf("NTC:");
  if (ntcIndex != -1) {
    int tempStart = ntcIndex + 4; // 跳过"NTC:"
    int tempEnd = dataStr.indexOf("C", tempStart);
    
    if (tempEnd != -1) {
      String tempStr = dataStr.substring(tempStart, tempEnd);
      temperature = tempStr.toFloat(); // 保留小数部分
      
      Serial.printf("Parsed NTC temperature: %.1fC\n", temperature);
    }
  }

  // 解析心率和血氧数据
  int hrIndex = dataStr.indexOf("HR:");
  int spo2Index = dataStr.indexOf("S:");
  
  if (hrIndex != -1 && spo2Index != -1) {
    // 解析心率
    int hrStart = hrIndex + 3; // 跳过"HR:"
    int hrEnd = dataStr.indexOf("bpm", hrStart);
    
    if (hrEnd != -1) {
      String hrStr = dataStr.substring(hrStart, hrEnd);
      heart_rate = hrStr.toInt();
      
      Serial.printf("Parsed heart rate: %d bpm\n", heart_rate);
    }
    
    // 解析血氧
    int spo2Start = spo2Index + 2; // 跳过"S:"
    int spo2End = dataStr.indexOf("%", spo2Start);
    
    if (spo2End != -1) {
      String spo2Str = dataStr.substring(spo2Start, spo2End);
      blood_oxygen = spo2Str.toInt();
      
      Serial.printf("Parsed blood oxygen: %d%%\n", blood_oxygen);
    }
  }

  // 解析MPU6050加速度数据
  int accIndex = dataStr.indexOf("Acc:");
  if (accIndex != -1) {
    int accStart = accIndex + 4; // 跳过"Acc:"
    int accEnd = dataStr.indexOf(" ", accStart);
    
    if (accEnd != -1) {
      String accStr = dataStr.substring(accStart, accEnd);
      acc_total = accStr.toFloat();
      
      Serial.printf("Parsed acc_total: %.2f\n", acc_total);
    }
    
    // 解析活动等级 "L:0"
    int lIndex = dataStr.indexOf("L:", accEnd);
    if (lIndex != -1) {
      int lStart = lIndex + 2; // 跳过"L:"
      int lEnd = dataStr.indexOf(" ", lStart);
      if (lEnd == -1) lEnd = dataStr.length();
      
      String lStr = dataStr.substring(lStart, lEnd);
      sports_mark = lStr.toInt();
      
      Serial.printf("Parsed sports_mark: %d\n", sports_mark);
    }
  }

  // 解析统计数据
  int statsIndex = dataStr.indexOf("Stats:");
  if (statsIndex != -1) {
    int statsStart = statsIndex + 6; // 跳过"Stats:"
    int statsEnd = dataStr.indexOf(" ", statsStart);
    if (statsEnd == -1) statsEnd = dataStr.length();
    
    String statsStr = dataStr.substring(statsStart, statsEnd);
    
    // 解析三个值：平均值,方差,最大值
    int firstComma = statsStr.indexOf(",");
    int secondComma = statsStr.indexOf(",", firstComma + 1);
    
    if (firstComma != -1 && secondComma != -1) {
      String avgStr = statsStr.substring(0, firstComma);
      String varStr = statsStr.substring(firstComma + 1, secondComma);
      String maxStr = statsStr.substring(secondComma + 1);
      
      acc_avg = avgStr.toFloat();
      acc_var = varStr.toFloat();
      acc_max = maxStr.toFloat();
      
      Serial.printf("Parsed stats - avg: %.2f, var: %.2f, max: %.2f\n", acc_avg, acc_var, acc_max);
    }
  }

  // 检测数据接收完成标志
  if (dataStr.indexOf("--- End ---") != -1) {
    hasNewData = true;
    Serial.println("Data collection completed, ready to upload");
  }

  if (length >= 3 && pData[0] == 0xAA && pData[length-1] == 0xBB) {
    heart_rate = pData[1];
    temperature = (float)pData[2];
    humidity = pData[3];

    Serial.printf("Parsed binary -> heart_rate: %d, temperature: %.1f, humidity: %d\n",
                  heart_rate, temperature, humidity);

    hasNewData = true;
  }
}

void uploadDataToCloud() {
  if (!hasNewData) return;
  
  Serial.print("MQTT connected: ");
  Serial.println(client.connected() ? "YES" : "NO");
  
  if (client.connected()) {
    char parmas[600];
    char jsonBuf[900];

    sprintf(parmas, "{\"PigID\":{\"value\":\"%s\"},\"PIG_STALL_ID\":{\"value\":\"%s\"},\"temp\":{\"value\":%.1f},\"heart_rate\":{\"value\":%d},\"blood_oxygen\":{\"value\":%d},\"acc_total\":{\"value\":%.2f},\"sports_mark\":{\"value\":%d},\"acc_avg\":{\"value\":%.2f},\"acc_var\":{\"value\":%.2f},\"acc_max\":{\"value\":%.2f}}", 
            pig_id.c_str(), stall_id.c_str(), temperature, heart_rate, blood_oxygen, acc_total, sports_mark, acc_avg, acc_var, acc_max);
    Serial.println(parmas);
    sprintf(jsonBuf, ONENET_TOPIC_PROP_FORMAT, postMsgId++, parmas);
    Serial.print("JSON length: ");
    Serial.println(strlen(jsonBuf));
    Serial.println(jsonBuf);
    if (client.publish(ONENET_TOPIC_PROP_POST, jsonBuf)) {
      Serial.println("Post all data success!");
    } else {
      Serial.println("Post all data failed!");
      Serial.print("Client state: ");
      Serial.println(client.state());
    }
    
    hasNewData = false;
  }
}

bool connectToServer() {
  Serial.print("Connecting to ");
  Serial.println(pServerAddress->toString().c_str());

  if (pClient == nullptr) {
    pClient = BLEDevice::createClient();
    pClient->setClientCallbacks(new MyClientCallback());
  }

  Serial.println("Connecting...");

  bool success = pClient->connect(*pServerAddress, BLE_ADDR_TYPE_PUBLIC);

  if (!success) {
    Serial.println("Failed to connect with PUBLIC, trying RANDOM...");
    success = pClient->connect(*pServerAddress, BLE_ADDR_TYPE_RANDOM);
  }

  if (!success) {
    Serial.println("Failed to connect!");
    return false;
  }

  Serial.println("Connected to device!");

  BLERemoteService* pRemoteService = pClient->getService(serviceUUID);
  if (pRemoteService == nullptr) {
    Serial.print("Failed to find NUS service UUID: ");
    Serial.println(serviceUUID.toString().c_str());
    pClient->disconnect();
    return false;
  }
  Serial.println("Found NUS service");

  pTxCharacteristic = pRemoteService->getCharacteristic(txUUID);
  if (pTxCharacteristic == nullptr) {
    Serial.print("Failed to find TX characteristic UUID: ");
    Serial.println(txUUID.toString().c_str());
    pClient->disconnect();
    return false;
  }
  Serial.println("Found TX characteristic");

  pRxCharacteristic = pRemoteService->getCharacteristic(rxUUID);
  if (pRxCharacteristic == nullptr) {
    Serial.print("Failed to find RX characteristic UUID: ");
    Serial.println(rxUUID.toString().c_str());
    pClient->disconnect();
    return false;
  }
  Serial.println("Found RX characteristic");

  if (pRxCharacteristic->canNotify()) {
    pRxCharacteristic->registerForNotify([](BLERemoteCharacteristic* pBLERemoteCharacteristic,
                                             uint8_t* pData, size_t length, bool isNotify) {
      parseAndUploadData(pData, length);
    });
    Serial.println("Registered for notifications on RX characteristic");
  } else {
    Serial.println("RX characteristic cannot notify!");
  }

  connected = true;
  light_on();
  return true;
} // AI辅助生成：GLM5.0, 2026-4-03

void WiFi_Connect()
{
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    Serial.println("\nConnecting to WiFi...");
  }
  Serial.println("Connected to the WiFi network");
  Serial.println(WiFi.localIP());
}

void OneNet_Connect()
{
  client.setServer(mqtt_server, mqtt_port);
  client.connect(device_id, product_id, token);
  if(client.connected())
  {
    Serial.println("Connected to OneNet!");
  }
  else
  {
    Serial.println("Failed to connect to OneNet!");
  }
  client.subscribe(ONENET_TOPIC_PROP_SET);
  client.subscribe(ONENET_TOPIC_PROP_POST_REPLY);
  client.setCallback([](char* topic, byte* payload, unsigned int length) {
    Serial.print("Message arrived [");
    Serial.print(topic);
    Serial.print("] ");
    for (int i = 0; i < length; i++) {
      Serial.print((char)payload[i]);
    }
    Serial.println();
    if(strcmp(topic, ONENET_TOPIC_PROP_SET) == 0)
    {
      DynamicJsonDocument doc(100);
      DeserializationError error = deserializeJson(doc, payload);
      if (error) {
        Serial.print(F("deserializeJson() failed: "));
        Serial.println(error.c_str());
        return;
      }
      JsonObject setAlinkMsgObj = doc.as<JsonObject>();
      JsonObject params = setAlinkMsgObj["params"];

      serializeJsonPretty(setAlinkMsgObj, Serial);
      String str = setAlinkMsgObj["id"];
      char SendBuf[100];
      sprintf(SendBuf, "{\"id\":\"%s\",\"code\":200,\"msg\":\"success\"}", str.c_str());
      Serial.println(SendBuf);
      delay(100);
      if(client.publish(ONENET_TOPIC_PROP_SET_REPLY, SendBuf))
      {
        Serial.println("Send set reply success!");
      }
      else
      {
        Serial.println("Send set reply failed!");
      }
    }
  });
} // AI辅助生成：GLM5.0, 2026-4-03

void start_scan() {
  Serial.println("Starting BLE scan...");
  BLEScan* pBLEScan = BLEDevice::getScan();
  pBLEScan->setAdvertisedDeviceCallbacks(new MyAdvertisedDeviceCallbacks());
  pBLEScan->setActiveScan(true);
  pBLEScan->start(0, false);
}

void setup() {
  Serial.begin(9600);
  while (!Serial) {
    ;
  }
  Serial.println("ESP32-C3 BLE Client Starting...");

  LED_init();
  light_off();

  BLEDevice::init("ESP32-C3-BLE-Client");
  BLEDevice::setMTU(23);

  client.setBufferSize(1024);
  
  WiFi_Connect();
  OneNet_Connect();
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi_Connect();
  }
  if (!client.connected()) {
    OneNet_Connect();
  }
  client.loop();
  
  // 统一上传数据到OneNet平台
  uploadDataToCloud();

  if (doConnect) {
    if (connectToServer()) {
      Serial.println("Successfully connected to nRF51822!");
      Serial.println("Now receiving sensor data...");
      doConnect = false;
    } else {
      Serial.println("Failed to connect, restarting scan...");
      doConnect = false;
      delay(1000);
      start_scan();
    }
  } else if (!connected) {
    start_scan();
  }

  delay(100);
}