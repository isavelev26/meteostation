#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include "DHT.h"
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <time.h>


WiFiUDP ntpUDP;

NTPClient timeClient(ntpUDP, "pool.ntp.org", 3 * 3600, 60000);

#define DHTPIN D2          // Пин подключения DHT11
#define DHTTYPE DHT11      // Тип датчика DHT11
DHT dht(DHTPIN, DHTTYPE);

// ======= НАСТРОЙКИ =======
const char* ssid = "Robocop";
const char* password = "78989764";
const String BOT_TOKEN = "5167506430:AAEi4OgXuiARlGnq3S7Rx7pJjSyc-CEoQE8";
const unsigned long BOT_MTBS = 100;  // Проверка сообщений бота раз в 1 сек
const unsigned long SENSOR_INTERVAL = 1000; // Измерения раз в 10 сек


float deltaTemp = 1.0;   // Порог изменения температуры для уведомления
float deltaHum = 5.0;    // Порог изменения влажности для уведомления

// ======= Telegram =======
WiFiClientSecure client;
UniversalTelegramBot bot(BOT_TOKEN, client);
unsigned long lastBotTime;
unsigned long lastSensorTime;
float lastTemp = 0;
float lastHum = 0;

// ======= ВРЕМЯ (через NTP) =======
void setupTime() {
  // Москва GMT+3
  configTime(3 * 3600, 0, "pool.ntp.org", "time.nist.gov");
  Serial.println("Синхронизация времени...");
  time_t now = time(nullptr);
  while (now < 100000) {
    delay(100);
    Serial.print(".");
    now = time(nullptr);
  }
  Serial.println("\nВремя синхронизировано!");
}

// ======= ФОРМАТИРОВАНИЕ ВРЕМЕНИ =======
String getLocalTimeString() {
  time_t now = time(nullptr);
  struct tm* timeinfo = localtime(&now);
  char buffer[30];
  strftime(buffer, sizeof(buffer), "%d.%m.%Y %H:%M:%S", timeinfo);
  return String(buffer);
}

// ======= ОБРАБОТКА КОМАНД БОТА =======
void handleNewMessages(int numNewMessages) {
  for (int i = 0; i < numNewMessages; i++) {
    String chat_id = bot.messages[i].chat_id;
    String text = bot.messages[i].text;

    if (text == "/start") {
      bot.sendMessage(chat_id, 
        "Привет! Я твой датчик DHT11 🌡️\n\n"
        "Доступные команды:\n"
        "/temp — показать температуру\n"
        "/humid — показать влажность\n"
        "/status — показать всё сразу", "");
    } 
    else if (text == "/temp") {
      float t = dht.readTemperature();
      bot.sendMessage(chat_id, "Температура: " + String(t) + "°C", "");
    } 
    else if (text == "/humid") {
      float h = dht.readHumidity();
      bot.sendMessage(chat_id, "Влажность: " + String(h) + "%", "");
    } 
    else if (text == "/status") {
      float t = dht.readTemperature();
      float h = dht.readHumidity();
      String msg = "📊 Показания DHT11:\nТемпература: " + String(t) + "°C\nВлажность: " + String(h) + "%\nВремя: " + getLocalTimeString();
      bot.sendMessage(chat_id, msg, "");
    }
  }
}

// ======= SETUP =======
void setup() {
  Serial.begin(115200);
  dht.begin();

  WiFi.begin(ssid, password);
  Serial.print("Подключение к Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi подключен!");
  Serial.println(WiFi.localIP());

  client.setInsecure(); // Отключаем проверку SSL
  setupTime();

  bot.sendMessage("798715819", "✅ ESP8266 подключена к Wi-Fi!. Время: " + getLocalTimeString(), "");
}

// ======= LOOP =======
void loop() {
  // Проверяем входящие команды
  if (millis() - lastBotTime > BOT_MTBS) {
    int numNewMessages = bot.getUpdates(bot.last_message_received + 1);
    while (numNewMessages) {
      handleNewMessages(numNewMessages);
      numNewMessages = bot.getUpdates(bot.last_message_received + 1);
    }
    lastBotTime = millis();
  }

 time_t now = time(nullptr);
  struct tm* timeinfo = localtime(&now);

  static int lastSentMinute = -1; // Чтобы не отправлять дважды в ту же минуту

  int minuteNow = timeinfo->tm_min;
  int secondNow = timeinfo->tm_sec;

  // Если сейчас ровно 00, 15, 30 или 45 минута (и секунд < 5, чтобы не проскочить)
  if ((minuteNow % 15 == 0) && (secondNow < 5) && (minuteNow != lastSentMinute)) {
    float t = dht.readTemperature();
    float h = dht.readHumidity();

    if (!isnan(t) && !isnan(h)) {
      String msg = "⏰ Периодический отчёт (каждые 15 мин)\n"
                   "Температура: " + String(t) + "°C\n"
                   "Влажность: " + String(h) + "%\n"
                   "Время: " + getLocalTimeString();
      bot.sendMessage(CHAT_ID, msg, "");
      lastSentMinute = minuteNow; // Запоминаем, что уже отправили
      Serial.println("Отправлен 15-минутный отчёт.");
    }
  }


  // Проверяем показания датчика
  if (millis() - lastSensorTime > SENSOR_INTERVAL) {
    float t = dht.readTemperature();
    float h = dht.readHumidity();

    if (isnan(t) || isnan(h)) {
      Serial.println("Ошибка чтения с DHT!");
      return;
    }

    Serial.printf("Температура: %.1f°C  Влажность: %.1f%%\n", t, h);

    if (abs(t - lastTemp) > deltaTemp || abs(h - lastHum) > deltaHum) {
      String msg = "⚠️ Изменение параметров!\n"
                   "Температура: " + String(t) + "°C\n"
                   "Влажность: " + String(h) + "%\n"
                   "Время замера: " + getLocalTimeString();
      bot.sendMessage("798715819", msg, "");
      lastTemp = t;
      lastHum = h;
    }

    lastSensorTime = millis();
  }
}