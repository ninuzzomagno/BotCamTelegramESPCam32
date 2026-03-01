#include "camera.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>

const char* ssid = "";
const char* password = "";

const char* BOT_token = "";
String ID_chat = "";

WiFiClientSecure client;

UniversalTelegramBot bot(BOT_token,client);

bool flash=LOW;
bool systemActive=true;

sensor_t *s = nullptr;
uint8_t *prev_frame = nullptr;
camera_fb_t *data = nullptr; // la tua foto

void startMessage(){
  String mess="Bot esp32 cam per videosorveglianza.\n\n/flash : per attivare e disattivare il flash.\n/photo : per scattare una foto.\n/activate : attiva il sistema.\n /deactivate : disattiva il sistema.\n\nRicordare che finchè non viene chiesto nulla al bot in automatico viene effettuato un check per il motion detection.\nIn caso di intrusi si riceverà in automatico una foto.";
  bot.sendMessage(ID_chat,mess,"");
}

void flashCam(){
  flash=!flash;
  if(flash == HIGH){
    bot.sendMessage(ID_chat,"Flash attivo","");
  }
  else{
    bot.sendMessage(ID_chat,"Flash disattivato","");
    }
  digitalWrite(LED_GPIO_NUM,flash);
}

void connectToWiFi(){
  WiFi.begin(ssid,password);
  client.setCACert(TELEGRAM_CERTIFICATE_ROOT);
  Serial.print("Connessione WIFI: ");
  while(WiFi.status()!=WL_CONNECTED){
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnessione riuscita.");
}

void setup() {
  Serial.begin(115200);
  Serial.setDebugOutput(true);
  pinMode(LED_GPIO_NUM,OUTPUT);
  digitalWrite(LED_GPIO_NUM,flash);
  while(!Serial){}
  Serial.println("Porta seriale inizializzata");

  configCameraGrayscale();
  s = esp_camera_sensor_get();

  connectToWiFi();

  Serial.println("Configurazione iniziale completata.");
}

void inviaFoto(){

  if(prev_frame){
    free(prev_frame);
    prev_frame=nullptr;
  }
  esp_camera_deinit();
  configCameraJpeg();
  delay(1000);

  data=nullptr;
  data=esp_camera_fb_get();
  if(!data){
    Serial.println("Niente foto");
    return;
  }

  Serial.printf("Sto inviando la foto alla chat %s di dimensione %i\n",ID_chat,data->len);
  bot.sendMessage(ID_chat,"Invio foto...","");

  String server = "api.telegram.org";
  String path = "/bot" + String(BOT_token) + "/sendPhoto";
  if (client.connect(server.c_str(), 443)) {
    String boundary = "RandomBoundary12345";

    // Costruisci l'header
    String head = "--" + boundary + "\r\n";
    head += "Content-Disposition: form-data; name=\"chat_id\"\r\n\r\n" + ID_chat + "\r\n";
    head += "--" + boundary + "\r\n";
    head += "Content-Disposition: form-data; name=\"photo\"; filename=\"esp32.jpg\"\r\n";
    head += "Content-Type: image/jpeg\r\n\r\n";

    String tail = "\r\n--" + boundary + "--\r\n";

    size_t totalLength = head.length() + data->len + tail.length();

    client.printf("POST %s HTTP/1.1\r\n", path.c_str());
    client.printf("Host: %s\r\n", server.c_str());
    client.println("Content-Type: multipart/form-data; boundary=" + boundary);
    client.printf("Content-Length: %d\r\n", totalLength);
    client.println();
    client.print(head);
    client.write(data->buf, data->len);
    client.print(tail);
  }

  bot.sendMessage(ID_chat,"Fatto.","");

  esp_camera_fb_return(data);
  data=nullptr;

  esp_camera_deinit();
  configCameraGrayscale();
  delay(1000);
}

bool confrontaFrame(uint8_t*frame1,uint8_t*frame2){
  float diff=0;
  float tot_pixel=320*240;
  for(int i=0;i<tot_pixel;i++){
    diff+=abs(frame1[i]-frame2[i]);
  }
  float meanDiff=diff/tot_pixel;
  Serial.printf("Confronto frame: %f\n",meanDiff);
  return (meanDiff>20);
}

float curr = 0.0;

void loop(){
  if(WiFi.status()==WL_CONNECTED){

    int num_message=bot.getUpdates(bot.last_message_received+1);
    if(num_message>0){
      if(bot.messages[0].text=="/flash"){
        flashCam();
      }
      else if(bot.messages[0].text=="/start"){
        startMessage();
      }
      else if(bot.messages[0].text =="/photo"){
        inviaFoto();
      }
      else if(bot.messages[0].text=="/activate"){
        systemActive=true;
        bot.sendMessage(ID_chat,"Sistema attivo.","");
      }
      else if(bot.messages[0].text="/deactivate"){
        systemActive=false;
        bot.sendMessage(ID_chat,"Sistema disattivato.","");
        if(prev_frame){
          free(prev_frame);
          prev_frame=nullptr;
          if(data){
            esp_camera_fb_return(data);
            data=nullptr;
          }
        }
      }
      else{
        bot.sendMessage(ID_chat,"Comando sconosciuto.","");
      }
    }
    else if(systemActive && millis()-curr>1000){
      Serial.println("Modalità motion detection.");
      data=nullptr;
      data=esp_camera_fb_get();
      if(!prev_frame){
        Serial.println("Salvo il frame attuale.");
        prev_frame=(uint8_t*)malloc(data->len);
        memcpy(prev_frame,data->buf,data->len);
      }
      else{
        Serial.println("Confronto col frame precedente.");
        if(confrontaFrame(data->buf,prev_frame)){
          esp_camera_fb_return(data);
          bot.sendMessage(ID_chat,"Movimento rilevato...","");
          inviaFoto();
        }
        else{
          memcpy(prev_frame,data->buf,data->len);
        }
      }
      if(data){
        esp_camera_fb_return(data);
      }
      curr = millis();
    }
  }
  else{
    connectToWiFi();
  }
  delay(500);
}
