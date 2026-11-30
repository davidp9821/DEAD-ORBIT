/* DEAD ORBIT - CPE2200 semester project
 * David Park
 * Platform: STM32L476RG / USART2 115200 8N1
 * C engine + ARM Thumb oxygen-calculation routine.
 */
#include "dead_orbit.h"
#include "dead_orbit_art.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_INPUT 32
#define DECK_A_COUNT 5

typedef enum {
    CRYO = 0, CRYO_HALL, HUB, ENG_HALL, ENGINEERING,
    COMMS_HALL, COMMS, BRIDGE_HALL, BRIDGE, ROOM_COUNT
} Location;

typedef enum { EASY = 1, HARD = 2 } Difficulty;
typedef enum { ENGINEER = 1, PILOT = 2 } CharacterClass;
typedef enum { PLAYING = 0, PAUSED, VICTORY, ALT_END, OXYGEN_LOST } Outcome;
typedef enum { BACK_TO_MENU = 0, RESTART_GAME, QUIT_PROGRAM } GameAction;

typedef struct {
    Location location;
    Difficulty difficulty;
    CharacterClass character;
    Outcome outcome;
    int oxygen;
    unsigned char hasKeycard, hasTool, hasDecoder;
    unsigned char captainLogRead, reactorManualRead, transmissionRead;
    unsigned char echoTalked, marcusHelped, ariaTalked, vossRead;
    unsigned char powerRestored, signalDecoded, navigationReady;
    unsigned char corruptNavUsed;
    unsigned short visitedRooms;
} Game;

static Game g;
static int hasGame = 0;

static const char *const roomNames[ROOM_COUNT] = {
    "Cryosleep Chamber", "Cryosleep Hallway", "Central Corridor",
    "Engineering Hallway", "Engineering Bay", "Communications Hallway",
    "Communications Room", "Bridge Hallway", "Command Bridge"
};

/* Adjacency forms two visibly different sections, joined at the hub. */
static const unsigned short exits[ROOM_COUNT] = {
    (1u << CRYO_HALL),
    (1u << CRYO) | (1u << HUB),
    (1u << CRYO_HALL) | (1u << ENG_HALL) | (1u << COMMS_HALL) | (1u << BRIDGE_HALL),
    (1u << HUB) | (1u << ENGINEERING),
    (1u << ENG_HALL),
    (1u << HUB) | (1u << COMMS),
    (1u << COMMS_HALL),
    (1u << HUB) | (1u << BRIDGE),
    (1u << BRIDGE_HALL)
};

/* Print small formatted lines without using dynamic memory. */
static void out(const char *fmt, ...)
{
    char buffer[240];
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(buffer, sizeof(buffer), fmt, ap);
    va_end(ap);
    DO_IO_Write(buffer);
}

static void rule(void) { DO_IO_Write(DO_ART_RULE); }

static int getNumber(int low, int high)
{
    char input[MAX_INPUT];
    char *end;
    long value;
    for (;;) {
        DO_IO_Write("> ");
        if (!DO_IO_ReadLine(input, sizeof(input))) return low - 1;
        value = strtol(input, &end, 10);
        if (end != input && *end == '\0' && value >= low && value <= high)
            return (int)value;
        out("Please enter a number from %d to %d.\r\n", low, high);
    }
}

static int askYesNo(const char *message)
{
    char input[MAX_INPUT];
    for (;;) {
        out("%s [Y/N]\r\n> ", message);
        if (!DO_IO_ReadLine(input, sizeof(input))) return 0;
        if (input[0] == 'y' || input[0] == 'Y' || input[0] == '1') return 1;
        if (input[0] == 'n' || input[0] == 'N' || input[0] == '0') return 0;
        DO_IO_Write("Type Y or N.\r\n");
    }
}

static const char *done(int value) { return value ? "DONE" : "PENDING"; }
static char itemMark(int acquired, char icon) { return acquired ? '-' : icon; }

static char mapPlayer(Location location)
{
    return (g.location == location) ? 'X' : ' ';
}

/* Generate current map markers from game state; art draws the map itself. */
static void showMap(void)
{
    DO_ArtMapState state = {0};
    state.cryo = mapPlayer(CRYO);
    state.cryoHall = mapPlayer(CRYO_HALL);
    state.hub = mapPlayer(HUB);
    state.engineeringHall = mapPlayer(ENG_HALL);
    state.engineering = mapPlayer(ENGINEERING);
    state.commsHall = mapPlayer(COMMS_HALL);
    state.comms = mapPlayer(COMMS);
    state.bridgeHall = mapPlayer(BRIDGE_HALL);
    state.bridge = mapPlayer(BRIDGE);
    state.keycard = itemMark(g.hasKeycard, 'K');
    state.tool = itemMark(g.hasTool, 'T');
    state.decoder = itemMark(g.hasDecoder, 'D');
    state.hasKeycard = g.hasKeycard;
    state.powerRestored = g.powerRestored;
    state.signalDecoded = g.signalDecoded;
    state.navigationReady = g.navigationReady;

    rule();
    DO_Art_DrawMap(&state);
    out("\r\nCURRENT POSITION: %s\r\n", roomNames[g.location]);
    out("POWER: %s  |  SIGNAL: %s  |  NAVIGATION: %s\r\n",
        done(g.powerRestored), done(g.signalDecoded), done(g.navigationReady));
}

static void showInventory(void)
{
    rule();
    DO_IO_Write("INVENTORY\r\n");
    out("Security Keycard : %s\r\n", g.hasKeycard ? "YES" : "NO");
    out("Repair Tool      : %s\r\n", g.hasTool ? "YES" : "NO");
    out("Signal Decoder   : %s\r\n", g.hasDecoder ? "YES" : "NO");
    out("Reactor Manual   : %s\r\n", g.reactorManualRead ? "READ" : "UNREAD");
    out("Captain Voss Log : %s\r\n", g.vossRead ? "VIEWED" : "UNREAD");
}

static void showJournal(void)
{
    rule();
    DO_IO_Write("QUEST JOURNAL / MISSION STATUS\r\n");
    out("1. Find Security Keycard .... %s\r\n", done(g.hasKeycard));
    out("2. Restore Reactor Power ... %s\r\n", done(g.powerRestored));
    out("3. Decode Distress Signal .. %s\r\n", done(g.signalDecoded));
    out("4. Review Voss Recording ... %s\r\n", done(g.vossRead));
    out("5. Restore Navigation ...... %s\r\n", done(g.navigationReady));
    out("Crew clues: Marcus=%s  Aria=%s  ECHO=%s\r\n",
        g.marcusHelped ? "helped" : "unknown",
        g.ariaTalked ? "spoken" : "unknown",
        g.echoTalked ? "spoken" : "unknown");
    if (g.corruptNavUsed) DO_IO_Write("WARNING: Damaged navigation data caused oxygen loss.\r\n");
}

static void showStatus(void)
{
    rule();
    out("PLAYER: %s | MODE: %s | OXYGEN: %d%%\r\n",
        g.character == ENGINEER ? "Engineer" : "Pilot",
        g.difficulty == EASY ? "Easy" : "Hard", g.oxygen);
    out("LOCATION: %s\r\n", roomNames[g.location]);
    out("POWER: %s | SIGNAL: %s | NAV: %s\r\n",
        done(g.powerRestored), done(g.signalDecoded), done(g.navigationReady));
}

/* Location-to-art references only; ASCII literals live in dead_orbit_art.c. */
static const char *const roomArt[ROOM_COUNT] = {
    [CRYO] = DO_ART_CRYO,
    [CRYO_HALL] = DO_ART_CRYO_HALL,
    [HUB] = DO_ART_HUB,
    [ENG_HALL] = DO_ART_ENG_HALL,
    [ENGINEERING] = DO_ART_ENGINEERING,
    [COMMS_HALL] = DO_ART_COMMS_HALL,
    [COMMS] = DO_ART_COMMS,
    [BRIDGE_HALL] = DO_ART_BRIDGE_HALL,
    [BRIDGE] = DO_ART_BRIDGE
};

static void showScene(void)
{
    rule();
    out("LOCATION: %s   |   OXYGEN: %d%%\r\n", roomNames[g.location], g.oxygen);
    /* Choose the illustration that reflects the player's repair progress.
     * No extra states, allocation, or image buffers are required. */
    const char *sceneArt = roomArt[g.location];
    switch (g.location) {
    case CRYO:
        if (g.powerRestored) sceneArt = DO_ART_CRYO_POWER;
        break;
    case HUB:
        if (g.navigationReady) sceneArt = DO_ART_HUB_ALL;
        else if (g.signalDecoded) sceneArt = DO_ART_HUB_COMMS;
        else if (g.powerRestored) sceneArt = DO_ART_HUB_POWER;
        break;
    case ENGINEERING:
        if (g.powerRestored) sceneArt = DO_ART_ENGINEERING_ON;
        break;
    case COMMS:
        if (g.signalDecoded) sceneArt = DO_ART_COMMS_ON;
        else if (g.powerRestored) sceneArt = DO_ART_COMMS_POWER;
        break;
    case BRIDGE:
        if (g.navigationReady) sceneArt = DO_ART_BRIDGE_ON;
        break;
    default: break;
    }
    DO_IO_Write(sceneArt);
    switch (g.location) {
    case CRYO:
        if (g.powerRestored)
            DO_IO_Write("The cryo pods are now powered. The security compartment remains open.\r\n");
        else DO_IO_Write("Your pod is open. The other crew pods are cold and empty.\r\n"
                         "Emergency lights reveal a security compartment.\r\n");
        break;
    case CRYO_HALL:
        if (g.powerRestored)
            DO_IO_Write("Ceiling lights turn on over the thawing cryo wing.\r\n");
        else DO_IO_Write("Ice crystals cling to the walls. Footsteps lead toward the hub.\r\n");
        break;
    case HUB:
        if (g.navigationReady)
            DO_IO_Write("All primary systems are online. ECHO awaits your destination.\r\n");
        else if (g.signalDecoded)
            DO_IO_Write("The decoded signal pulses across the corridor displays.\r\n");
        else if (g.powerRestored)
            DO_IO_Write("Full lighting returns to the corridor. Reactor power is stable.\r\n");
        else DO_IO_Write("The ship branches into Engineering, Comms and the Command Bridge.\r\n");
        break;
    case ENG_HALL:
        if (g.powerRestored)
            DO_IO_Write("The coolant pipes are steady. Engineering lights glow green.\r\n");
        else DO_IO_Write("Pipes hiss through this maintenance corridor.\r\n");
        break;
    case ENGINEERING:
        if (g.powerRestored) DO_IO_Write("The reactor glows steadily; its consoles show GREEN.\r\n");
        else DO_IO_Write("The reactor is dark. Marcus Vale is trapped near the control panel.\r\n");
        break;
    case COMMS_HALL:
        if (g.signalDecoded)
            DO_IO_Write("Clear signal indicators chase along the restored radio cabling.\r\n");
        else if (g.powerRestored)
            DO_IO_Write("Power flows through the hallway. The radio is still searching.\r\n");
        else DO_IO_Write("Damaged wiring crackles above the route to the radio room.\r\n");
        break;
    case COMMS:
        if (g.signalDecoded) DO_IO_Write("The recovered distress frequency pulses on the main display.\r\n");
        else DO_IO_Write("Static blankets every screen. Aria appears to be trapped but fixing something....\r\n");
        break;
    case BRIDGE_HALL:
        if (g.navigationReady)
            DO_IO_Write("The bridge lights report full navigation and engine readiness.\r\n");
        else if (g.powerRestored)
            DO_IO_Write("The security reader is illuminated beside the bridge hatch.\r\n");
        else DO_IO_Write("A secured blast door stands between you and the Command Bridge.\r\n");
        break;
    case BRIDGE:
        if (g.navigationReady) DO_IO_Write("The stars resolve into a navigable course. The ship is ready.\r\n");
        else DO_IO_Write("The starfield drifts. A damaged navigation panel flickers.\r\n");
        break;
    default: break;
    }
    g.visitedRooms |= (unsigned short)(1u << g.location);
}

static void showKeycardArt(void) { DO_IO_Write(DO_ART_KEYCARD); }
static void showToolArt(void)    { DO_IO_Write(DO_ART_TOOL); }
static void showDecoderArt(void) { DO_IO_Write(DO_ART_DECODER); }

static void interactItem(void)
{
    int choice;
    rule();
    switch (g.location) {
    case CRYO:
        DO_IO_Write("1. Examine cryopod / collect keycard\r\n"
                    "2. Read captain's emergency log\r\n0. Back\r\n");
        choice = getNumber(0, 2);
        if (choice == 1) {
            if (!g.hasKeycard) {
                g.hasKeycard = 1;
                showKeycardArt();
                DO_IO_Write("You recover the Security Keycard from your pod.\r\n");
            } else DO_IO_Write("Your keycard is already in your inventory.\r\n");
        } else if (choice == 2) {
            g.captainLogRead = 1;
            DO_IO_Write("LOG: Unscheduled course deviation. Security lockdown.\r\n"
                        "The captain left a recording on the Command Bridge.\r\n");
        }
        break;
    case ENGINEERING:
        DO_IO_Write("1. Collect Repair Tool\r\n2. Read reactor restart manual\r\n0. Back\r\n");
        choice = getNumber(0, 2);
        if (choice == 1) {
            if (!g.hasTool) {
                g.hasTool = 1;
                showToolArt();
                DO_IO_Write("Repair Tool added to inventory.\r\n");
            } else DO_IO_Write("You already have the Repair Tool.\r\n");
        } else if (choice == 2) {
            g.reactorManualRead = 1;
            DO_IO_Write("REACTOR MANUAL: The first switch is BLUE.\r\n"
                        "The RED switch must come immediately before GREEN.\r\n");
        }
        break;
    case COMMS:
        DO_IO_Write("1. Collect Signal Decoder\r\n2. Read transmission logs\r\n0. Back\r\n");
        choice = getNumber(0, 2);
        if (choice == 1) {
            if (!g.hasDecoder) {
                g.hasDecoder = 1;
                showDecoderArt();
                DO_IO_Write("Signal Decoder added to inventory.\r\n");
            } else DO_IO_Write("Signal Decoder already collected.\r\n");
        } else if (choice == 2) {
            g.transmissionRead = 1;
            DO_IO_Write("TRANSMISSION: Frequency starts with 4, ends with 7.\r\n"
                        "The middle digit is even. Distress frequency was altered.\r\n");
        }
        break;
    case BRIDGE:
        DO_IO_Write("1. Inspect navigation computer\r\n"
                    "2. USE damaged navigation database\r\n0. Back\r\n");
        choice = getNumber(0, 2);
        if (choice == 1) {
            DO_IO_Write("WARNING: Cached route data may be corrupted.\r\n"
                        "Captain Voss left a separate hologram recording.\r\n");
        } else if (choice == 2) {
            if (g.vossRead) {
                DO_IO_Write("You already have Voss's safe route. Ignore the old data.\r\n");
            } else if (g.corruptNavUsed) {
                DO_IO_Write("Damaged records disabled. Review Voss's recording.\r\n");
            } else {
                g.corruptNavUsed = 1;
                DO_IO_Write("ALERT! Incorrect course activates emergency thrusters.\r\n"
                            "Hull damage! Navigation resets; recording required.\r\n");
                g.oxygen = DO_SubtractOxygen(g.oxygen, 20);
                out("Oxygen -20%%. Remaining: %d%%\r\n", g.oxygen);
                if (g.oxygen == 0) g.outcome = OXYGEN_LOST;
            }
        }
        break;
    default:
        DO_IO_Write("No collectible items in this location.\r\n");
        break;
    }
}

static void talkToCharacter(void)
{
    int option;
    rule();
    DO_IO_Write("1. Consult ECHO (ship AI)\r\n");
    if (g.location == ENGINEERING) DO_IO_Write("2. Speak to Marcus Vale\r\n");
    if (g.location == COMMS) DO_IO_Write("2. Speak to Aria Chen\r\n");
    if (g.location == BRIDGE) DO_IO_Write("2. Play Captain Voss recording\r\n");
    DO_IO_Write("0. Back\r\n");
    option = getNumber(0, (g.location == ENGINEERING || g.location == COMMS || g.location == BRIDGE) ? 2 : 1);
    if (option == 0) return;
    if (option == 1) {
        g.echoTalked = 1;
        if (g.navigationReady) {
            DO_IO_Write("ECHO: All three systems report GREEN. The star charts are stable.\r\n"
                        "ECHO: We can return to Earth with proof of sabotage, or trace the\r\n"
                        "signal into the unknown. Captain's chair is yours.\r\n");
        } else if (g.signalDecoded) {
            DO_IO_Write("ECHO: Signal 427 is confirmed. Its metadata was altered by hand.\r\n"
                        "ECHO: Someone on this ship knew the transmission was coming.\r\n"
                        "ECHO: Reach the Bridge and review Captain Voss's recording.\r\n");
        } else if (g.powerRestored) {
            DO_IO_Write("ECHO: Reactor output is steady. Light floods the corridors.\r\n"
                        "ECHO: The Comms deck has power again; Lieutenant Chen is alive.\r\n"
                        "ECHO: Decode the distress signal to recover navigation data.\r\n");
        } else {
            DO_IO_Write("ECHO: My memory is fragmented. Most crew pods are empty.\r\n"
                        "ECHO: The reactor in Engineering must be restored first.\r\n");
        }
        return;
    }
    if (g.location == ENGINEERING) {
        if (!g.hasTool) {
            DO_IO_Write("MARCUS: I'm trapped. Use a Repair Tool to free me.\r\n");
        } else if (!g.marcusHelped) {
            g.marcusHelped = 1;
            DO_IO_Write("You free Marcus from a collapsed panel.\r\n"
                        "MARCUS: Thank you! The reactor sequence is BLUE, RED, GREEN.\r\n");
        } else if (g.powerRestored) {
            DO_IO_Write("MARCUS: You did it! The core is stable and the lights are back.\r\n"
                        "MARCUS: The reactor was deliberately shut down, not damaged.\r\n"
                        "MARCUS: Someone wanted us stranded. Check the signal records.\r\n");
        } else {
            DO_IO_Write("MARCUS: BLUE, RED, GREEN. Restore the switches in that order.\r\n");
        }
    } else if (g.location == COMMS) {
        if (!g.powerRestored) DO_IO_Write("Aria's compartment is locked until power returns.\r\n");
        else {
            g.ariaTalked = 1;
            if (g.navigationReady) {
                DO_IO_Write("ARIA: Coordinates are stable! We're no longer drifting.\r\n"
                            "ARIA: I've copied every log. Whatever you choose, we have answers.\r\n");
            } else if (g.signalDecoded) {
                DO_IO_Write("ARIA: We cracked 427. Look at this second, hidden header!\r\n"
                            "ARIA: It points to the missing crew and an unknown beacon.\r\n"
                            "ARIA: Bring that data to the Bridge. Voss knew something.\r\n");
            } else {
                DO_IO_Write("ARIA: Thanks for saving me! The distress frequency is 427.\r\n"
                            "ARIA: It came through only seconds before the sabotage.\r\n");
            }
        }
    } else if (g.location == BRIDGE) {
        g.vossRead = 1;
        if (g.navigationReady) {
            DO_IO_Write("CAPTAIN VOSS (recorded): If navigation is online, you survived.\r\n"
                        "VOSS: Take the ship home with these logs, or find our missing crew.\r\n"
                        "VOSS: Whatever path you choose, let the truth survive.\r\n");
        } else {
            DO_IO_Write("CAPTAIN VOSS (recorded): If you hear this, the stars have lied.\r\n"
                        "VOSS: I counted one pulse short of twenty in the dark.\r\n"
                        "VOSS: Then four lamps answered from the bridge seal.\r\n"
                        "VOSS: Someone copied our trail backward. The loudest\r\n"
                        "VOSS: beacon was planted to draw us away. Order matters.\r\n"
                        "VOSS: The last four marks were erased before I could\r\n"
                        "VOSS: save them. Do not let the autopilot guess.\r\n"
                        "ECHO: The recording's key recovered a third route fragment.\r\n"
                        "ECHO: Its final symbols are still unreadable.\r\n");
        }
    }
}

static void showMovementOptions(void)
{
    int options[ROOM_COUNT];
    int count = 0;
    int target, choice, i;
    rule();
    out("MOVE FROM: %s\r\n", roomNames[g.location]);
    for (i = 0; i < ROOM_COUNT; ++i) {
        if ((exits[g.location] & (1u << i)) != 0u) {
            options[count++] = i;
            out("%d. %s\r\n", count, roomNames[i]);
        }
    }
    DO_IO_Write("0. Cancel\r\n");
    choice = getNumber(0, count);
    if (choice == 0) return;
    target = options[choice - 1];
    if (target == BRIDGE && !g.hasKeycard) {
        DO_IO_Write("ACCESS DENIED: Bridge requires the Security Keycard.\r\n");
        return;
    }
    out("TRAVEL: %s  -->  %s\r\n", roomNames[g.location], roomNames[target]);
    if (!askYesNo("Confirm travel to the selected location?")) {
        DO_IO_Write("Movement canceled. You stayed in place.\r\n");
        return;
    }
    g.location = (Location)target;
    showScene();
}

static void puzzleFail(void)
{
    const int penalty = (g.difficulty == EASY) ? 10 : 40;
    g.oxygen = DO_SubtractOxygen(g.oxygen, penalty);
    out("INCORRECT. Oxygen -%d%%. Remaining: %d%%\r\n", penalty, g.oxygen);
    if (g.oxygen == 0) {
        g.outcome = OXYGEN_LOST;
        DO_IO_Write("WARNING: Oxygen depleted. All life support has failed.\r\n");
    } else DO_IO_Write("You can attempt this puzzle again.\r\n");
}

static void solvePuzzle(void)
{
    int answer;
    rule();
    if (g.location == ENGINEERING) {
        if (g.powerRestored) { DO_IO_Write("Reactor is already online.\r\n"); return; }
        if (!g.hasTool) { DO_IO_Write("LOCKED: Collect the Repair Tool first.\r\n"); return; }
        DO_IO_Write("PUZZLE 1 / REACTOR RESTART\r\n"
                    "Choose the correct order of power switches:\r\n"
                    "1. RED - BLUE - GREEN\r\n"
                    "2. BLUE - RED - GREEN\r\n"
                    "3. GREEN - RED - BLUE\r\n");
        /* Easy Mode gives in-puzzle hints; Hard Mode gives none. */
        if (g.difficulty == EASY) {
            if (g.marcusHelped || g.character == ENGINEER)
                DO_IO_Write("HINT: BLUE, RED, GREEN.\r\n");
            else
                DO_IO_Write("HINT: BLUE first, RED immediately before GREEN.\r\n");
        }
        DO_IO_Write("0. Cancel\r\n");
        answer = getNumber(0, 3);
        if (answer == 0) return;
        if (answer == 2) {
            g.powerRestored = 1;
            DO_IO_Write("SUCCESS! Reactor online. Emergency power restored.\r\n"
                        "ECHO: ENGINEERING restored. All decks now receive power.\r\n");
            if (g.marcusHelped)
                DO_IO_Write("MARCUS: I knew you could do it! Find Aria in Communications.\r\n"
                            "MARCUS: And listen... those cuts in the wiring were deliberate.\r\n");
            showScene(); /* Unveil the restored reactor artwork immediately. */
        } else puzzleFail();
    } else if (g.location == COMMS) {
        if (!g.powerRestored) { DO_IO_Write("LOCKED: Restore reactor power first.\r\n"); return; }
        if (g.signalDecoded) { DO_IO_Write("Transmission already decoded.\r\n"); return; }
        if (!g.hasDecoder) { DO_IO_Write("LOCKED: Collect the Signal Decoder first.\r\n"); return; }
        DO_IO_Write("PUZZLE 2 / DISTRESS FREQUENCY\r\n"
                    "Select the correct three-digit frequency:\r\n"
                    "1. 274\r\n2. 427\r\n3. 472\r\n");
        /* In-puzzle assistance is disabled entirely on Hard Mode. */
        if (g.difficulty == EASY) {
            if (g.ariaTalked || g.transmissionRead)
                DO_IO_Write("HINT: Aria says 427.\r\n");
            else
                DO_IO_Write("HINT: First digit 4, last digit 7.\r\n");
        }
        DO_IO_Write("0. Cancel\r\n");
        answer = getNumber(0, 3);
        if (answer == 0) return;
        if (answer == 2) {
            g.signalDecoded = 1;
            DO_IO_Write("SUCCESS! Coordinates from transmission recovered.\r\n"
                        "ECHO: A second encrypted header suggests this was no accident.\r\n");
            if (g.ariaTalked)
                DO_IO_Write("ARIA: We found it! Someone routed our missing crew's beacon\r\n"
                            "ARIA: through the same signal. Take it to the Command Bridge.\r\n");
            showScene(); /* Reveal newly active communications equipment. */
        } else puzzleFail();
    } else if (g.location == BRIDGE) {
        if (g.navigationReady) { DO_IO_Write("Navigation already restored.\r\n"); return; }
        if (!g.hasKeycard || !g.powerRestored || !g.signalDecoded) {
            DO_IO_Write("LOCKED: Keycard, reactor power, and decoded signal required.\r\n");
            return;
        }
        DO_IO_Write("PUZZLE 3 / NAVIGATION ARRAY\r\n"
                    "The route codes are damaged. The final four marks are missing.\r\n");
        if (!g.vossRead) {
            /* Without Voss's key only the two dangerous decoy records exist.
             * Players may attempt them (and suffer a wrong-answer penalty),
             * or cancel and investigate the captain's recording. */
            DO_IO_Write("Only TWO incomplete route fragments are visible:\r\n"
                        "1. 88-23-????\r\n"
                        "2. 04-19-????\r\n"
                        "ARCHIVE: Another entry is sealed. Look for an older record.\r\n"
                        "0. Cancel\r\n");
            answer = getNumber(0, 2);
            if (answer != 0) puzzleFail();
            return;
        }
        DO_IO_Write("The captain's recording unlocked a THIRD partial entry.\r\n"
                    "Find the order hidden in the message:\r\n"
                    "1. 88-23-????\r\n"
                    "2. 04-19-????\r\n"
                    "3. 19-04-????\r\n");
        if (g.difficulty == EASY)
            DO_IO_Write("HINT: Voss described two counts, then warned about reversal.\r\n");
        DO_IO_Write("0. Cancel\r\n");
        answer = getNumber(0, 3);
        if (answer == 0) return;
        if (answer == 3) {
            g.navigationReady = 1;
            DO_IO_Write("SUCCESS! Navigation restored. Final decision unlocked.\r\n"
                        "ECHO: All systems online. The captain's final command is yours.\r\n"
                        "ECHO: Choose Earth, or pursue the signal linked to our missing crew.\r\n");
            showScene(); /* Reveal repaired bridge and final-decision status. */
        } else puzzleFail();
    } else {
        DO_IO_Write("There is no puzzle in this location.\r\n");
    }
}

static void finalDecision(void)
{
    int option;
    if (g.location != BRIDGE || !g.navigationReady || g.oxygen <= 0) {
        DO_IO_Write("FINAL CHOICE LOCKED: Repair navigation on the Command Bridge.\r\n");
        return;
    }
    rule();
    DO_IO_Write("FINAL DECISION: Where will you take the ship?\r\n"
                "1. Return to Earth\r\n2. Follow the mysterious signal\r\n0. Back\r\n");
    option = getNumber(0, 2);
    if (option == 1) g.outcome = VICTORY;
    if (option == 2) g.outcome = ALT_END;
}

static GameAction endScreen(void)
{
    int option;
    rule();
    if (g.outcome == OXYGEN_LOST) {
        DO_IO_Write(DO_ART_GAME_OVER);
        DO_IO_Write("The warning sirens fade as the last oxygen reserve empties.\r\n"
                    "The bridge goes dark. The ship continues its silent orbit,\r\n"
                    "its unanswered transmissions drifting into distant space.\r\n"
        			".\r\n.\r\n.\r\n"
                    "ECHO: No life signs detected.\r\n");
    } else if (g.outcome == VICTORY) {
        DO_IO_Write(DO_ART_EARTH);
        DO_IO_Write("\r\nEARTHBOUND / MISSION COMPLETE\r\n"
                    "The reactor holds. Navigation locks onto the recovered course,\r\n"
                    "and the engines rise from a tired hum to a powerful roar.\r\n"
                    "Beyond the bridge glass, the blue curve of Earth grows\r\n"
                    "from a distant star into the promise of home.\r\n\r\n"
                    "The recovered logs prove someone sabotaged the vessel.\r\n"
        			"Although still mysterious as to the reasons of this crisis.."
                    "For the first time since waking in the cold lost space,\r\n"
                    "you know your crew's disappearance will not be forgotten.\r\n");
        if (g.marcusHelped)
            DO_IO_Write("MARCUS: Engines are steady. You got us through, Captain. (*winks)\r\n");
        if (g.ariaTalked)
            DO_IO_Write("ARIA: Excellent job! I'm transmitting the evidence ahead to Earth right now.\r\n");
        DO_IO_Write("ECHO: Congratulation, sir! We will be arriving to our home in no time.\r\n"
                    "\r\nREWARD: EARTHBOUND - YOU WIN!\r\n");
    } else {
        DO_IO_Write(DO_ART_UNKNOWN);
        DO_IO_Write("\r\nINTO THE UNKNOWN / ALTERNATE ENDING\r\n"
                    "You turn the ship away from the safe course to Earth.\r\n"
                    "The mysterious frequency 427 grows stronger with every\r\n"
                    "kilometer, until its pulse matches the emergency beacon\r\n"
                    "issued to the crew who vanished during the accident.\r\n\r\n"
                    "A vast, luminous anomaly unfolds ahead. Inside it, a\r\n"
                    "cluster of small lights flashes the ASTRA-9 rescue code.\r\n"
                    "They might be the missing crew. They might be a trap.\r\n"
                    "You order ECHO to save the logs and prepare for contact.\r\n");
        if (g.ariaTalked)
            DO_IO_Write("ARIA: That's our crew beacon. Someone has to be alive out there!\r\n");
        if (g.marcusHelped)
            DO_IO_Write("MARCUS: Whatever's beyond that light, the engine is ready.\r\n");
        DO_IO_Write("ECHO: New mission confirmed. We are not alone.\r\n"
                    "\r\nREWARD: ALTERNATE ENDING - INTO THE UNKNOWN\r\n");
    }
    DO_IO_Write("\r\n1. Play again / Restart\r\n2. Main Menu\r\n0. Quit Program\r\n");
    option = getNumber(0, 2);
    if (option == 1) return RESTART_GAME;
    if (option == 0) return QUIT_PROGRAM;
    return BACK_TO_MENU;
}

static void gameInstructions(void)
{
    rule();
    DO_IO_Write("DEAD ORBIT - INSTRUCTIONS\r\n"
                "Goal: Restore reactor, decode signal, repair navigation.\r\n\r\n"
                "Explore Cryosleep, Engineering, Communications, Bridge.\r\n"
                "Move through hallways and different rooms.\r\n"
                "Look for a Keycard [K], Repair Tool [T], Decoder [D].\r\n"
                "Talk to ECHO, Marcus, Aria, and Captain Voss for clues.\r\n"
                "Penalties: Easy -10% O2, Hard -40% O2.\r\n"
                "At 0% oxygen, the game ends.\r\n"
                "Type help or an action number for decisions.\r\n"
                "Numbers + ENTER; Y/N confirms each travel move once.\r\n");
}

static void startNewGame(void)
{
    int value;
    memset(&g, 0, sizeof(g));
    g.location = CRYO;
    g.oxygen = 100;
    g.outcome = PLAYING;
    hasGame = 1;
    rule();
    DO_IO_Write("SELECT YOUR CHARACTER\r\n"
                "1. Engineer  (understands reactor controls)\r\n"
                "2. Pilot     (recognizes navigation routes)\r\n");
    value = getNumber(1, 2);
    g.character = (CharacterClass)value;
    DO_IO_Write("\r\nSELECT DIFFICULTY\r\n"
                "1. Easy (-10% oxygen per puzzle mistake)\r\n"
                "2. Hard (-40% oxygen per puzzle mistake)\r\n");
    value = getNumber(1, 2);
    g.difficulty = (Difficulty)value;
    rule();
    DO_IO_Write("DEAD ORBIT: You awaken from cryosleep.\r\n"
                "Systems are down. Most of the crew are missing.\r\n"
                "A broken voice echoes through the ship: ECHO ONLINE.\r\n");
    showScene();
}

/* Commands are available even when the numbered menu is hidden.
 * HELP only displays the menu; it does not change command numbering.
 * Option 0 is hidden at the compact prompt until the endgame, but
 * remains available to pause. Option 9 has been removed permanently.
 * Option 10 is shown at the compact prompt only when the final decision
 * can be made: navigation restored, player on Bridge, oxygen above zero. */
static int finalOptionAvailable(void)
{
    return g.navigationReady && g.location == BRIDGE && g.oxygen > 0;
}

static void showActions(void)
{
    showStatus();
    DO_IO_Write("ACTIONS\r\n"
                "1. Move to another room / hallway\r\n"
                "2. Examine / collect item\r\n"
                "3. Talk to character / view recording\r\n"
                "4. Attempt room puzzle\r\n"
                "5. Display map\r\n"
                "6. Inventory\r\n"
                "7. Quest journal\r\n"
                "8. Status / revisit room description\r\n");
    if (finalOptionAvailable())
        DO_IO_Write("10. Final decision (navigation restored)\r\n");
    DO_IO_Write("0. Main Menu (progress preserved)\r\n");
}

/* Read a command from the same input prompt in either display state.
 * A valid number works immediately, even if HELP has not been typed.
 * HELP is case-insensitive and only prints the list, then asks again.
 * 0 always pauses; it becomes visible on the compact endgame prompt. */
static int readGameplayCommand(void)
{
    char input[MAX_INPUT];
    char *start;
    char *end;
    long value;
    for (;;) {
        DO_IO_Write("> ");
        if (!DO_IO_ReadLine(input, sizeof(input))) return 0;

        start = input;
        while (*start == ' ' || *start == '\t') ++start;
        end = start + strlen(start);
        while (end > start && (end[-1] == ' ' || end[-1] == '\t')) --end;
        *end = '\0';

        if (strlen(start) == 4 &&
            (start[0] == 'h' || start[0] == 'H') &&
            (start[1] == 'e' || start[1] == 'E') &&
            (start[2] == 'l' || start[2] == 'L') &&
            (start[3] == 'p' || start[3] == 'P')) {
            showActions();
            continue;
        }

        value = strtol(start, &end, 10);
        if (end != start && *end == '\0' &&
            ((value >= 0 && value <= 8) ||
             (value == 10 && finalOptionAvailable())))
            return (int)value;

        /* This avoids exposing the hidden 0 option until HELP is used. */
        DO_IO_Write("Invalid command. Type help to list available actions.\r\n");
    }
}

static GameAction pauseToMainMenu(void)
{
    g.outcome = PAUSED;
    DO_IO_Write("Game paused. Main Menu > 2 resumes this session.\r\n");
    return BACK_TO_MENU;
}

static GameAction gameLoop(void)
{
    int choice;
    while (g.outcome == PLAYING) {
        out("\r\n[%s | O2: %d%%]\r\n", roomNames[g.location], g.oxygen);
        DO_IO_Write("help - Show player actions\r\n");
        if (finalOptionAvailable()) {
            DO_IO_Write("10. Final decision (navigation restored)\r\n"
                        "0. Main Menu (progress preserved)\r\n");
        }
        choice = readGameplayCommand();
        if (choice == 0) return pauseToMainMenu();

        switch (choice) {
        case 1: showMovementOptions(); break;
        case 2: interactItem(); break;
        case 3: talkToCharacter(); break;
        case 4: solvePuzzle(); break;
        case 5: showMap(); break;
        case 6: showInventory(); break;
        case 7: showJournal(); break;
        case 8: showScene(); break;
        case 10: finalDecision(); break;
        default: break;
        }
    }
    hasGame = 0;
    return endScreen();
}

void DO_Run(void)
{
    GameAction action = BACK_TO_MENU;
    int option;
    DO_IO_Write("\r\nDEAD ORBIT - STM32L476RG / USART2 115200\r\n");
    for (;;) {
        if (action == RESTART_GAME) {
            startNewGame();
            action = gameLoop();
            continue;
        }
        if (action == QUIT_PROGRAM) break;
        rule();
        DO_IO_Write(DO_ART_MAIN_MENU_TITLE);
        DO_IO_Write("1. Start New Game\r\n"
                    "2. Continue Game\r\n"
                    "3. Instructions\r\n"
                    "0. Quit\r\n");
        option = getNumber(0, 3);
        switch (option) {
        case 1:
            if (hasGame && !askYesNo("Start over and lose current progress?")) break;
            startNewGame();
            action = gameLoop();
            break;
        case 2:
            if (!hasGame || g.outcome != PAUSED) {
                DO_IO_Write("No paused game to continue. Start a new game.\r\n");
            } else {
                g.outcome = PLAYING;
                showScene();
                action = gameLoop();
            }
            break;
        case 3: gameInstructions(); break;
        case 0: action = QUIT_PROGRAM; break;
        default: break;
        }
    }
    rule();
    DO_IO_Write("DEAD ORBIT closed. \r\n");
}
