#pragma once
// Opcional. Copie para secrets.h (que não vai para o git) só se quiser alguma opção abaixo.
// O Wi-Fi se configura pelo celular (a placa abre a própria rede). Se definir WIFI_SSID aqui, ela só é usada
// enquanto nenhuma rede tiver sido salva pela tela.
// #define WIFI_SSID     "nome-da-sua-rede"
// #define WIFI_PASSWORD "senha-da-rede"
// Opcional: exige este valor no cabeçalho X-Monitor-Token (defina MONITOR_TOKEN igual no PC).
// #define MONITOR_TOKEN "troque-isto"
// Opcional: a ESP32-4848S040 não vem com buzzer. Se ligar um buzzer passivo num GPIO livre,
// informe o pino para ouvir um bipe quando o Claude pedir permissão ou terminar uma tarefa longa.
// #define BUZZER_PIN 40
// Opcional: senha para atualizar o firmware pela rede (Arduino IDE ou http://claude-monitor.local/update).
// Sem ela, a placa cria uma senha aleatória no primeiro boot e mostra em Configurações.
// #define OTA_PASSWORD "troque-isto"
