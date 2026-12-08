#ifndef GAME_H
#define GAME_H

#include <nds.h>
#include <stdbool.h>

// Dimensioni native schermo Nintendo DS
#define SCREEN_W 256
#define SCREEN_H 192

// Limiti mondo e Blast Zones (oltre questi bordi scatta il KO)
#define BLAST_LEFT   -56.0f
#define BLAST_RIGHT  312.0f
#define BLAST_TOP    -78.0f
#define BLAST_BOTTOM 246.0f

// Dimensioni personaggi (piu' piccoli rispetto all'arena, per avere piu' spazio di gioco)
#define FIGHTER_W 12.0f
#define FIGHTER_H 18.0f

// Costanti gameplay
#define MAX_JUMPS       3
#define MAX_PARTICLES   96
#define MAX_PLATFORMS   6
#define MAX_THROWN      4

typedef enum {
    STATE_TITLE,
    STATE_MODE_SELECT,
    STATE_CHAR_SELECT,
    STATE_STAGE_SELECT,
    STATE_COUNTDOWN,
    STATE_PLAYING,
    STATE_PAUSED,
    STATE_GAMEOVER,
    STATE_NET_LOBBY        // Connessione Wi-Fi tra due DS + selezione personaggi online
} GameState;

typedef enum {
    MODE_1P_CPU,
    MODE_2P_LOCAL,
    MODE_TRAINING,
    MODE_NET               // 1v1 tra due Nintendo DS via Wi-Fi
} GameMode;

typedef enum {
    DIFF_EASY = 0,
    DIFF_MEDIUM = 1,
    DIFF_HARD = 2
} CpuDifficulty;

typedef enum {
    LEGEND_HALVARD = 0,
    LEGEND_ASTERION  = 1,
    LEGEND_VESPER    = 2,
    LEGEND_SKOLL = 3,
    LEGEND_COUNT  = 4
} LegendId;

typedef enum {
    STAGE_VALHOLM = 0,
    STAGE_FANGWILD   = 1,
    STAGE_TWILIGHT   = 2,
    STAGE_COUNT      = 3
} StageId;

// Sistema di attacchi direzionali: 8 direzioni del D-Pad (le diagonali sinistra/destra
// sono speculari rispetto alla direzione in cui guarda il personaggio, quindi le classi
// distinte sono 6) x Terra/Aria x Leggero/Pesante = 24 mosse diverse.
typedef enum {
    DIRC_NEUTRAL = 0,   // nessuna direzione
    DIRC_SIDE,          // sinistra / destra
    DIRC_UP,            // su
    DIRC_DOWN,          // giu'
    DIRC_UPSIDE,        // diagonale su-avanti
    DIRC_DOWNSIDE,      // diagonale giu'-avanti
    DIRC_COUNT
} DirClass;

// AttackType: 0 = nessun attacco, altrimenti 1 + indice nella tabella mosse
// indice = (pesante ? 12 : 0) + (aria ? 6 : 0) + DirClass
typedef int AttackType;
#define ATK_NONE 0
#define ATK_MOVE_COUNT 24
#define ATK_MAKE(heavy, air, dirc) (1 + ((heavy) ? 12 : 0) + ((air) ? 6 : 0) + (dirc))
#define ATK_IS_HEAVY(a) ((a) > 12)
#define ATK_IS_AIR(a)   ((((a) - 1) % 12) >= 6)
#define ATK_DIRC(a)     (((a) - 1) % 6)

// Flag di movimento applicati all'avvio della mossa
#define MV_SET_VX   0x01   // vx = vx_param * facing
#define MV_SET_VY   0x02   // vy = vy_param
#define MV_DAMP_VX  0x04   // vx *= 0.4
#define MV_MIN_VY   0x08   // vy = max(vy, vy_param)
#define MV_RECOVERY 0x10   // spinta verso l'alto usabile una sola volta per salto

typedef struct {
    const char *name;
    s8 startup, active, recovery;   // frame
    s8 hx, hy, hw, hh;              // hitbox (guardando a destra): x relativo al centro, y relativo alla testa
    u8 dmg, dmgWeapon;
    float kb;                       // knockback base
    s16 angle;                      // angolo di lancio (gradi, negativo = verso il basso)
    u8 moveFlags;
    float vxParam, vyParam;
    // Effetti visivi (guardando a destra; angoli schermo: 0 = avanti, 90 = giu')
    s8 arcCx, arcCy;                // centro scia relativo al centro del corpo
    u8 arcRadius, arcThick;
    s16 arcStart, arcEnd;
    s16 wpnStart, wpnEnd;           // rotazione arma: 0 = in alto, 90 = avanti, 180 = in basso
} MoveDef;

extern const MoveDef MOVES[ATK_MOVE_COUNT];

typedef enum {
    BUF_NONE = 0,
    BUF_LIGHT,
    BUF_HEAVY,
    BUF_JUMP,
    BUF_DODGE,
    BUF_WEAPON
} BufferedAction;

typedef struct {
    const char *name;
    const char *title;
    const char *weaponName;
    int atk;        // 1..10
    int dex;        // 1..10
    int def;        // 1..10
    int spd;        // 1..10
    u16 primaryColor;
    u16 secondaryColor;
    u16 sigColor;
    u16 weaponColor;
} LegendInfo;

typedef struct {
    float x, y, w, h;
    bool isSoft;    // true = piattaforma attraversabile dal basso e con GIU'
    u16 topColor;
    u16 bodyColor;
} Platform;

typedef struct {
    const char *name;
    const char *subtitle;
    u16 skyTop;
    u16 skyBottom;
    int platformCount;
    Platform platforms[MAX_PLATFORMS];
} StageInfo;

typedef struct {
    int id;                 // 0 = P1, 1 = P2/CPU
    bool isCpu;
    LegendId legend;
    float x, y;
    float vx, vy;
    float w, h;
    int facing;             // 1 = destra, -1 = sinistra
    int jumpsLeft;
    bool onGround;
    bool onWall;
    int wallDir;            // -1 muro a sinistra, 1 muro a destra

    // Sistema aggrappo ai bordi (Ledge Grab)
    bool onLedge;
    int ledgePlatformIdx;
    int ledgeDir;           // 1 = appeso al bordo sinistro (guarda a destra), -1 = bordo destro
    int ledgeTimer;         // Frame trascorsi appeso al bordo
    int ledgeCooldown;      // Cooldown per evitare ri-aggancio immediato quando si scende

    int dropThroughTimer;   // Permette di scendere dalle piattaforme soft

    int damage;             // Percentuale danno (0..999%)
    int stocks;             // Vite rimaste
    int kos;                // Eliminazioni fatte
    int totalDamageDealt;

    bool hasWeapon;
    AttackType currentAttack;
    int attackTimer;        // Frame rimanenti dell'attacco
    int attackTotalFrames;
    bool attackHasHit;      // Evita multi-hit nello stesso attacco
    int gcRingTimer;        // Effetto anello Gravity Cancel in aria
    bool recoveryUsed;      // Spinta verso l'alto del pesante gia' usata in questo salto

    // Input buffer a 6 frame per combo fluide al 100%
    BufferedAction bufferType;
    int bufferTimer;
    bool bufUp;
    bool bufDown;
    bool bufLeft;
    bool bufRight;

    int dodgeTimer;         // Frame di invulnerabilita'
    int dodgeCooldown;      // Attesa prima della prossima schivata
    int hitstunTimer;       // Blocco dopo aver subito un colpo
    int invulnSpawnTimer;   // Invulnerabilita' post-respawn

    float animTimer;        // Ciclo camminata
    float prevX, prevY;     // Per effetto scia
} Fighter;

typedef struct {
    bool active;
    float x, y;
    float vy;
    float bobTimer;
} WeaponPickup;

typedef struct {
    bool active;
    int ownerId;
    LegendId legend;
    float x, y;
    float vx, vy;
    float angle;
    int life;
} ThrownWeapon;

typedef struct {
    bool active;
    float x, y;
    float vx, vy;
    float size;
    int life;
    int maxLife;
    u16 color;
} Particle;

typedef struct {
    bool active;
    float x, y;
    float angle;
    int timer;
    u16 color;
} KoBeam;

typedef struct {
    GameState state;
    GameMode mode;
    CpuDifficulty difficulty;
    StageId stage;
    int startingStocks;
    bool soundEnabled;

    int menuCursor;
    int p1SelectCursor;
    int p2SelectCursor;
    bool p1Ready;
    bool p2Ready;

    int countdownTimer;     // 150 frame = 2.5 secondi
    int matchTimer;         // Frame trascorsi nel match
    int hitstopTimer;       // Fermo immagine su colpi pesanti
    int screenShakeTimer;
    float screenShakeMag;
    int weaponSpawnTimer;

    float camX, camY;
    float camZoom;

    int winnerId;           // 0 o 1
    Fighter fighters[2];
    WeaponPickup pickup;
    ThrownWeapon thrown[MAX_THROWN];
    Particle particles[MAX_PARTICLES];
    KoBeam koBeam;
} GameContext;

extern const LegendInfo LEGENDS[LEGEND_COUNT];
extern const StageInfo STAGES[STAGE_COUNT];
extern GameContext g_game;

#endif // GAME_H
