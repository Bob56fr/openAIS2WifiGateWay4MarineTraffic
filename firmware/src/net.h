#pragma once

// WiFi AP+STA, serveur TCP NMEA, diffusion UDP locale, envoi UDP aux agrégateurs AIS.
void net_init();
void net_loop();

void net_sendLocal(const char* line);         // clients TCP + broadcast UDP (AP et STA)
void net_sendAggregators(const char* line);   // MarineTraffic & co (UDP unicast)
