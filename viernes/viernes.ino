#include "Credenciales.h"
#include "WifiPantalla.h"
#include "DetectorVoz.h"

#define BT_DERECHO 14

// Variables globales para guardar la respuesta del servidor
String ultimoStatus = "";
String ultimoTexto  = "";
String ultimoError  = "";
String ultimoComando= "";

void ejecutarComandosViernes(String comando, String textoTranscrito) {
  tft.fillScreen(FONDO); // Limpiar pantalla

  if (comando == "encender") {
    mostrarLedVirtual(true);
    delay(3000);
  }
  else if (comando == "apagar") {
    mostrarLedVirtual(false);
    delay(3000);
  }
  else if (comando == "saludo") {
    tft.setTextColor(TFT_PINK, FONDO);
    imprimirTextoPantalla("¡Hola! Soy Viernes", false);
    delay(3000);
  }
  else if (comando == "tiempo") {
    HTTPClient http;
    http.begin(DEFAULT_SERVER_URL "/time.php");
    int httpCode = http.GET();
    if (httpCode == HTTP_CODE_OK) {
      String horaActual = http.getString();
      Serial.println(horaActual);
      imprimirTextoPantalla(horaActual, false);
    } else {
      imprimirTextoPantalla(textoTranscrito, false);
    }
    http.end();
    delay(3000);
  }
  else if (comando == "clima") {
    HTTPClient http;
    http.begin("https://api.open-meteo.com/v1/forecast?latitude=20.9753&longitude=-89.6169&current_weather=true");
    int httpCode = http.GET();
    if (httpCode == HTTP_CODE_OK) {
      String payload = http.getString();
      int currentWeatherPos = payload.indexOf("\"current_weather\":{");
      int tempIndex = payload.indexOf("\"temperature\":", currentWeatherPos) + 14;
      int commaIndex = payload.indexOf(",", tempIndex);
      String temperatura = payload.substring(tempIndex, commaIndex) + " C";
      
      tft.setTextSize(3);
      tft.setTextColor(TFT_YELLOW, FONDO);
      textoCentrado("Clima en Merida:", 50);
      tft.setTextSize(4);
      textoCentrado(temperatura, 90);
      Serial.print("Temperatura: ");
      Serial.println(temperatura);
    } else {
      imprimirTextoPantalla("Clima en Merida", false);
    }
    http.end();
    delay(3000);
  }
  else {
    imprimirTextoPantalla(textoTranscrito.length() > 0 ? textoTranscrito : "Comando no reconocido", false);
    delay(3000);
  }
}

void setup() {
    Serial.begin(115200);

    pinMode(BT_DERECHO, INPUT);

    // Inicializar pantalla táctil y red Wi-Fi
    configurarPantallaYRed();

    // Inicializar el amplificador MAX98357A
    if (!iniciarAltavoz()) {
        Serial.println("Error al iniciar el altavoz MAX98357A");
    } else {
        // Ejecutar beep/tono de prueba al arrancar para verificar el MAX98357A
        reproducirTonePrueba(1500, 1200); // Tono de 800 Hz durante 1 segundo
    }

    // Inicializar el micrófono y el modelo de Edge Impulse
    if (!iniciarDetectorVoz()) {
        Serial.println("Error al iniciar el detector de voz");
        while (1) {
            delay(100);
        }
    }
}

void loop() {
    int tx, ty;
    if (leerToquePantalla(tx, ty)) {
        procesarToque(tx, ty);
        delay(260); // Anti-rebote para evitar dobles toques accidentales
    }

    revisarSerialWiFi();
    gestionarConexion();

    // Solo escuchar el Wake Word cuando está en la cara principal
    // para no hacer lento el teclado táctil al configurar el Wi-Fi
    if (estadoActual != MODO_CARA) {
        delay(10);
        return;
    }

    if (escucharWakeWord("Wake", 0.75) || !digitalRead(BT_DERECHO)) {
        Serial.println("Escuchando y Grabando 5 segundos....");

        // Recibimos el struct con toda la información desacoplada
        RespuestaTranscripcion respuesta = grabarYEnviar(mostrarBarraProgresoGrabacion, DEFAULT_SERVER_URL "/upload.php");

        // Guardamos la respuesta en los strings globales
        ultimoStatus = respuesta.status;
        ultimoTexto  = respuesta.text;
        ultimoError  = respuesta.error;
        ultimoComando = respuesta.comando;

        if (respuesta.exito) {
            Serial.println("=== PETICION EXITOSA ===");
            Serial.println("Status  : " + ultimoStatus);
            Serial.println("Comando : " + ultimoComando);
            Serial.println("Texto   : " + ultimoTexto);
            Serial.println("========================");

            // Ejecuta visualmente lo que el servidor determinó (el audio ya se reprodujo en streaming)
            ejecutarComandosViernes(ultimoComando, ultimoTexto);
        } else {
            Serial.println("=== ERROR EN EL PROCESO ===");
            Serial.println("Status  : " + ultimoStatus);
            Serial.println("Error   : " + ultimoError);
            Serial.println("HTTP Code: " + String(respuesta.codigoHttp));
            Serial.println("===========================");
        }

        dibujarCaraNormal();

    } else {
        Serial.println("Escuchando....");
    }
}