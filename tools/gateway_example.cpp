// ============================================================
// main.cpp - Placa de Preço Inteligente (ESP32)
// ============================================================

#include <Arduino.h>
#include <TFT_eSPI.h>
#include "BleMesh.h"
#include "config.h"

TFT_eSPI tft = TFT_eSPI();

void atualizarDisplay(uint16_t id, uint32_t centavos, bool emPromo) {
    tft.fillScreen(TFT_BLACK);
    
    // Título / Cabeçalho
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextDatum(TC_DATUM);
    tft.drawString("NOWPRICE ESP32", 120, 20, 4);

    // Exibe o ID do Produto
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.drawString("PRODUTO #" + String(id), 120, 80, 2);

    // Formata o Preço (Ex: 2490 -> R$ 24,90)
    float valorReais = centavos / 100.0;
    String precoStr = "R$ " + String(valorReais, 2);
    precoStr.replace(".", ",");

    // Preço em destaque na tela
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.drawString(precoStr, 120, 130, 6);

    // Tag de Promoção
    if (emPromo) {
        tft.fillRect(40, 200, 160, 40, TFT_RED);
        tft.setTextColor(TFT_WHITE, TFT_RED);
        tft.drawString("PROMOÇÃO", 120, 210, 4);
    }
}

void setup() {
    Serial.begin(115200);
    delay(300);

    Serial.println("\n=== Gateway e Display BLE Mesh ===");
    Serial.println("Formato: <productId> <precoEmCentavos> [promo]");
    Serial.println("Exemplo: 1042 2490");
    Serial.println("Exemplo Promo: 1042 1990 promo");

    // Inicialização da Tela TFT
    tft.init();
    tft.setRotation(1); // 1 = Paisagem (Horizontal)
    tft.fillScreen(TFT_BLACK);

    // Mensagem Inicial
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    tft.drawString("AGUARDANDO DADOS...", 120, 120, 4);

    // Inicialização da Rede BLE Mesh
    Mesh.begin(0xFFFE); // ID reservado para gateway/master
}

void loop() {
    Mesh.loop();

    // Leitura de comandos via Serial
    if (Serial.available()) {
        String line = Serial.readStringUntil('\n');
        line.trim();
        if (line.length() == 0) return;

        int sp1 = line.indexOf(' ');
        if (sp1 < 0) {
            Serial.println("Formato inválido. Use: <id> <centavos> [promo]");
            return;
        }

        uint16_t productId = line.substring(0, sp1).toInt();
        String rest = line.substring(sp1 + 1);
        rest.trim();

        int sp2 = rest.indexOf(' ');
        uint32_t cents;
        bool promo = false;

        if (sp2 < 0) {
            cents = rest.toInt();
        } else {
            cents = rest.substring(0, sp2).toInt();
            promo = rest.substring(sp2 + 1).indexOf("promo") >= 0;
        }

        // Atualiza a própria tela da placa
        atualizarDisplay(productId, cents, promo);

        // Envia o novo preço via rádio BLE Mesh para as outras placas
        Mesh.broadcastPriceUpdate(productId, cents, promo);

        Serial.printf("-> Atualizado na tela e enviado BLE: produto %u = %lu centavos%s\n",
                      productId, (unsigned long)cents, promo ? " (promo)" : "");
    }

    delay(5);
}