#include <Arduino.h>
#include <WiFi.h>
#include <LittleFS.h>
#include <esp_task_wdt.h>
#include "ConfigSettings.h"
#include "SomfyNetwork.h"
#include "Web.h"
#include "WebAsync.h"
#include "Sockets.h"
#include "Utils.h"
#include "Somfy.h"
#include "RfStats.h"
#include "MQTT.h"
#include "GitOTA.h"
#include "Rollback.h"
#include "Recovery.h"
#include "ConfigFile.h"

ConfigSettings settings;
Web webServer;
SocketEmitter sockEmit;
SomfyNetwork net;
rebootDelay_t rebootDelay;
SomfyShadeController somfy;
RfStats rfStats;
MQTTClass mqtt;
GitUpdater git;

// setup() and loop() run the TLS connections (GitHub, MQTT), the port 8081 server and
// the sockets. The default 8 KB left too little during a certificate chain
// verification; an overflow resets the board with the reason "panic".
SET_LOOP_TASK_STACK_SIZE(10 * 1024);

uint32_t oldheap = 0;
void setup() {
  #if defined(LED_PIN) && LED_PIN != -1
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  #endif
  Serial.begin(115200);
  Serial.println();
  Serial.println("Startup/Boot....");
  somfyLockInit();
  OTARollback::checkBoot();
  handlePowerCycleReset();
  Serial.println("Mounting File System...");
  if(LittleFS.begin()) Serial.println("File system mounted successfully");
  else Serial.println("Error mounting file system");
  if(_pendingFactory) performFactoryReset();
  settings.begin();
  git.begin();
  if(_pendingNetSecuRecovery) resetAccessAndNetworkConfig();
  if(WiFi.status() == WL_CONNECTED) WiFi.disconnect(true);
  delay(10);
  Serial.println();
  if(git.bootUpdatePending()) {
    // Firmware update: network only. The shades are loaded (radio off) because
    // the file system image rewrite puts them back from memory; rolling codes
    // live in NVS and are not touched.
    if(ShadeConfigFile::exists() && !ShadeConfigFile::load(&somfy)) {
      Serial.println("Boot update cancelled: shades.cfg unreadable");
      git.cancelBootUpdate();
      ESP.restart();
    }
    mqtt.end();
    net.setup(false);
  }
  else {
    webServer.startup();
    webServer.begin();
    webAsync.begin();
    delay(1000);
    net.setup();
    somfy.begin();
    rfStats.begin();
  }
  // Reset (panic) when loop() hangs for 15 s. The core may have started the task
  // watchdog already; init() then fails and the settings are applied to the running one.
  const esp_task_wdt_config_t wdtConfig = {
    .timeout_ms = 15000,
    .idle_core_mask = 0, // the idle tasks are not watched
    .trigger_panic = true,
  };
  if(esp_task_wdt_init(&wdtConfig) == ESP_ERR_INVALID_STATE) esp_task_wdt_reconfigure(&wdtConfig);
  esp_task_wdt_add(NULL); //add current thread to WDT watch

}

void loop() {
  // put your main code here, to run repeatedly:
  //uint32_t heap = ESP.getFreeHeap();
  // One minute of loop without crash or watchdog reset = firmware is valid, cancel rollback.
  static bool fwValidated = false;
  if(!fwValidated && millis() > 60000) { OTARollback::markValid(); fwValidated = true; }
  // Single evaluation per pass: a reboot armed later in this pass fires at the top of the
  // next one a few ms later, which is what the 500-1000ms grace the callers arm is for --
  // it lets the HTTP response that requested the reboot flush first.
  // Read under the lock: the async handlers set reboot and rebootTime as a pair
  // under it, so a reboot never fires on a stale rebootTime before its response
  // has gone out.
  bool rebootNow;
  {
    SomfyGuard guard;
    rebootNow = rebootDelay.reboot && (int32_t)(millis() - rebootDelay.rebootTime) >= 0;
  }
  if(rebootNow) {
    SomfyGuard guard; // the async side must not touch MQTT, sockets or files while they close
    Serial.print("Rebooting after ");
    Serial.print(rebootDelay.rebootTime);
    Serial.println("ms");
    // A user-requested reboot proves the running firmware works: validate it so
    // quick successive reboots do not trip the OTA rollback. markValid() keeps
    // a marker set in this session (post-flash, pre-reboot) pending.
    OTARollback::markValid();
    rfStats.end();
    net.end();
    ESP.restart();
    return;
  }
  if(git.bootUpdateMode) {
    // Boot update: keep the network going, then download (see GitUpdater).
    esp_task_wdt_reset();
    net.loop();
    esp_task_wdt_reset();
    git.runBootUpdate();
    delay(10);
    return;
  }
  uint32_t timing = millis();

  {
    // Network upkeep pumps MQTT (whose receive callback drives the shades) and
    // the socket server, both shared with the async handlers.
    SomfyGuard guard;
    net.loop();
  }
  if(millis() - timing > 100) Serial.printf("Timing Net: %ldms\n", millis() - timing);
  timing = millis();
  esp_task_wdt_reset();
  // Release the OTA gate if a flash stalled (browser dropped mid-upload), so
  // somfy does not stay frozen waiting for a final chunk that never comes.
  webAsync.abortStalledOta();
  {
    // Async HTTP handlers run concurrently in the async_tcp task; everything
    // touching the somfy/rfStats world is serialized on this lock. During an
    // async OTA flash the radio is shut down and somfy must stay quiescent,
    // exactly as it does on the sync path (which blocks the loop task for the
    // whole upload), so skip this block until the flash completes. The flag is
    // read under the lock, where the upload handler sets it.
    SomfyGuard guard;
    if(!webAsync.otaInProgress) {
      somfy.loop();
      rfStats.loop();
    }
  }
  if(millis() - timing > 100) Serial.printf("Timing Somfy: %ldms\n", millis() - timing);
  timing = millis();
  esp_task_wdt_reset();
  if(net.connected() || net.softAPOpened) {
    if(!rebootDelay.reboot && net.connected() && !net.softAPOpened) {
      git.loop();
      esp_task_wdt_reset();
    }
    webServer.loop();
    esp_task_wdt_reset();
    if(millis() - timing > 100) Serial.printf("Timing WebServer: %ldms\n", millis() - timing);
    esp_task_wdt_reset();
    timing = millis();
    sockEmit.loop();
    if(millis() - timing > 100) Serial.printf("Timing Socket: %ldms\n", millis() - timing);
    esp_task_wdt_reset();
    timing = millis();
  }
  esp_task_wdt_reset();
}
