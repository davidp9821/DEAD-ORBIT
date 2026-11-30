#ifndef DEAD_ORBIT_ART_H
#define DEAD_ORBIT_ART_H

/* Snapshot of live map markers and system indicators.
 * The game engine owns all progress; the art module only renders it. */
typedef struct {
    char cryo, cryoHall, hub, engineeringHall, engineering;
    char commsHall, comms, bridgeHall, bridge;
    char keycard, tool, decoder;  /* '-' after collection; not drawn */
    int hasKeycard, powerRestored, signalDecoded, navigationReady;
} DO_ArtMapState;

void DO_Art_DrawMap(const DO_ArtMapState *state);

extern const char DO_ART_MAIN_MENU_TITLE[];
extern const char DO_ART_RULE[];

/* Unpowered room and hallway illustrations. */
extern const char DO_ART_CRYO_HALL[];
extern const char DO_ART_HUB[];
extern const char DO_ART_ENG_HALL[];
extern const char DO_ART_COMMS_HALL[];
extern const char DO_ART_BRIDGE_HALL[];

/* These constants remain in program flash (no runtime heap allocation). */
extern const char DO_ART_CRYO[];
extern const char DO_ART_ENGINEERING[];
extern const char DO_ART_COMMS[];
extern const char DO_ART_BRIDGE[];
extern const char DO_ART_KEYCARD[];
extern const char DO_ART_TOOL[];
extern const char DO_ART_DECODER[];
extern const char DO_ART_EARTH[];
extern const char DO_ART_UNKNOWN[];
extern const char DO_ART_GAME_OVER[];

extern const char DO_ART_HUB_POWER[];
extern const char DO_ART_HUB_COMMS[];
extern const char DO_ART_HUB_ALL[];
extern const char DO_ART_ENGINEERING_ON[];
extern const char DO_ART_COMMS_POWER[];
extern const char DO_ART_COMMS_ON[];
extern const char DO_ART_BRIDGE_ON[];
extern const char DO_ART_CRYO_POWER[];

#endif
