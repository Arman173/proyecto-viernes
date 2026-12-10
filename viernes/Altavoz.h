#ifndef ALTAVOZ_H
#define ALTAVOZ_H

#include <Arduino.h>
#include <driver/i2s.h>
#include <WiFiClient.h>

// Pines I2S para el amplificador MAX98357A (Asignados a I2S_NUM_1)
#define I2S_OUT_BCK  43   // Bit Clock (BCLK) - Ajusta según tus conexiones físicas
#define I2S_OUT_WS   44   // Word Select / LRC - Ajusta según tus conexiones físicas
#define I2S_OUT_DATA 10   // Data In (DIN)    - Ajusta según tus conexiones físicas
#define I2S_OUT_PORT I2S_NUM_1

// Configuración de audio
#define AUDIO_SAMPLE_RATE     22050
#define AMPLIFICADOR_GANANCIA 1.2     // Multiplicador opcional de volumen por software

// Inicializa el puerto I2S para salida de audio con el MAX98357A
inline bool iniciarAltavoz() {
    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX),
        .sample_rate = AUDIO_SAMPLE_RATE,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT,
        .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT, // Mono
        .communication_format = I2S_COMM_FORMAT_STAND_I2S,
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = 512,
        .use_apll = false
    };

    i2s_pin_config_t pin_config = {
        .bck_io_num = I2S_OUT_BCK,
        .ws_io_num = I2S_OUT_WS,
        .data_out_num = I2S_OUT_DATA,
        .data_in_num = I2S_PIN_NO_CHANGE
    };

    esp_err_t err = i2s_driver_install(I2S_OUT_PORT, &i2s_config, 0, NULL);
    if (err != ESP_OK) {
        Serial.printf("Error al instalar driver I2S de salida: %d\n", err);
        return false;
    }

    err = i2s_set_pin(I2S_OUT_PORT, &pin_config);
    if (err != ESP_OK) {
        Serial.printf("Error al configurar pines I2S de salida: %d\n", err);
        return false;
    }

    i2s_zero_dma_buffer(I2S_OUT_PORT);
    Serial.println("Altavoz MAX98357A inicializado correctamente.");
    return true;
}

// Reproduce en streaming (tiempo real) el audio PCM crudo recibido por el cliente HTTP
inline void reproducirStreamAudio(WiFiClient &stream) {
    const size_t MAX_AUDIO_BYTES = 22050 * 2 * 10; // Hasta ~10 s en 16-bit 22050 Hz
    uint8_t *pcmBuf = (uint8_t *)ps_malloc(MAX_AUDIO_BYTES);
    if (!pcmBuf) pcmBuf = (uint8_t *)malloc(MAX_AUDIO_BYTES);
    if (!pcmBuf) {
        Serial.println("Sin memoria para buffer PCM");
        return;
    }

    size_t totalBytes = 0;
    unsigned long tiempoUltimoLectura = millis();
    const unsigned long timeoutMs = 6000;

    while ((stream.connected() || stream.available() > 0) && totalBytes < MAX_AUDIO_BYTES) {
        if (stream.available() > 0) {
            size_t aLeer = stream.read(pcmBuf + totalBytes, MAX_AUDIO_BYTES - totalBytes);
            if (aLeer > 0) {
                totalBytes += aLeer;
                tiempoUltimoLectura = millis();
            }
        } else {
            if (millis() - tiempoUltimoLectura > timeoutMs) {
                Serial.println("Timeout esperando audio del stream.");
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(1));
        }
    }

    // Asegurar cantidad par de bytes (muestras de 16 bits)
    if (totalBytes % 2 != 0) {
        totalBytes -= 1;
    }

    if (totalBytes > 0) {
        if (AMPLIFICADOR_GANANCIA > 1) {
            int16_t *muestras = (int16_t *)pcmBuf;
            size_t numMuestras = totalBytes / sizeof(int16_t);
            for (size_t i = 0; i < numMuestras; i++) {
                int32_t val = (int32_t)muestras[i] * AMPLIFICADOR_GANANCIA;
                if (val > 32767) val = 32767;
                if (val < -32768) val = -32768;
                muestras[i] = (int16_t)val;
            }
        }

        size_t bytesEscritos = 0;
        i2s_write(I2S_OUT_PORT, pcmBuf, totalBytes, &bytesEscritos, portMAX_DELAY);
    }

    free(pcmBuf);
    i2s_zero_dma_buffer(I2S_OUT_PORT);
    Serial.printf("Reproducidos %u bytes de forma continua.\n", (unsigned)totalBytes);
}

inline void reproducirStreamAudioDebug(WiFiClient &stream) {
    uint8_t buffer[1024];
    size_t bytesEscritos = 0;
    size_t totalRecibidos = 0;
    unsigned long inicioStream = millis();
    unsigned long tiempoUltimoLectura = millis();
    unsigned long maxGapMs = 0;
    uint32_t vecesSinDatos = 0;
    const unsigned long timeoutMs = 4000;

    while (stream.connected() || stream.available() > 0) {
        if (stream.available() > 0) {
            unsigned long ahora = millis();
            unsigned long gap = ahora - tiempoUltimoLectura;
            if (gap > maxGapMs && totalRecibidos > 0) {
                maxGapMs = gap;
            }

            size_t aLeer = stream.read(buffer, sizeof(buffer));
            if (aLeer > 0) {
                tiempoUltimoLectura = millis();
                totalRecibidos += aLeer;

                size_t numMuestras = aLeer / sizeof(int16_t);
                if (numMuestras > 0) {
                    i2s_write(I2S_OUT_PORT, buffer, numMuestras * sizeof(int16_t), &bytesEscritos, portMAX_DELAY);
                }
            }
        } else {
            vecesSinDatos++;
            if (millis() - tiempoUltimoLectura > timeoutMs) {
                Serial.println("[DBG] Timeout esperando audio");
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(1));
        }
    }

    unsigned long duracionTotalMs = millis() - inicioStream;
    Serial.printf("[DBG] Bytes: %u | Duracion: %lu ms | Max gap: %lu ms | Vacios: %u\n",
                  (unsigned)totalRecibidos, duracionTotalMs, maxGapMs, vecesSinDatos);

    i2s_zero_dma_buffer(I2S_OUT_PORT);
}

// Reproduce un tono de prueba de 1 kHz durante un tiempo determinado (milisegundos)
inline void reproducirTonePrueba(int duracionMs = 1000, int frecuenciaHz = 1000) {
    size_t bytesEscritos = 0;
    int numMuestras = (AUDIO_SAMPLE_RATE * duracionMs) / 1000;
    int16_t *bufferTono = (int16_t *)malloc(512 * sizeof(int16_t));
    
    if (!bufferTono) return;

    int muestrasEnviadas = 0;
    float angulo = 0.0;
    float incrementoAngulo = (2.0 * M_PI * frecuenciaHz) / AUDIO_SAMPLE_RATE;

    Serial.println("Reproduciendo tono de prueba por el MAX98357A...");

    while (muestrasEnviadas < numMuestras) {
        int batchMuestras = (numMuestras - muestrasEnviadas > 512) ? 512 : (numMuestras - muestrasEnviadas);
        
        for (int i = 0; i < batchMuestras; i++) {
            // Generar onda senoidal con volumen moderado (3000 de amplitud para no saturar)
            bufferTono[i] = (int16_t)(3000 * sin(angulo));
            angulo += incrementoAngulo;
            if (angulo > 2.0 * M_PI) {
                angulo -= 2.0 * M_PI;
            }
        }

        i2s_write(I2S_OUT_PORT, (const char*)bufferTono, batchMuestras * sizeof(int16_t), &bytesEscritos, portMAX_DELAY);
        muestrasEnviadas += batchMuestras;
    }

    free(bufferTono);
    i2s_zero_dma_buffer(I2S_OUT_PORT);
    Serial.println("Tono de prueba finalizado.");
}

#endif