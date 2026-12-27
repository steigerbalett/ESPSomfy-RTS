#ifndef GITCERTS_H
#define GITCERTS_H
#include <pgmspace.h>

// Trust roots for the GitHub OTA and optional mqtts. Defined ONCE in
// GitCerts.cpp: as a static in this header every includer (GitOTA.cpp and
// MQTT.cpp) linked its own 8.6KB copy of the bundle.
extern const char GITHUB_ROOT_CAS[] PROGMEM;
// The three roots the GitHub hosts need, inside GITHUB_ROOT_CAS (see GitCerts.cpp).
const char *githubTlsRoots();
// The last two of them, enough for github.com and api.github.com. Every parsed root
// takes memory that the update check is short of.
const char *githubApiTlsRoots();
#endif
