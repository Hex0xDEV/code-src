/*
 * ============================================================================
 * CYBER VELOCITY v4.5 ULTIMATE - FIXED VERSION
 * Fixed: Boss Sync, Dialogue, Smooth Lerp, Cinematic, Achievements, Audio
 * Task 1: Fixed "Skip to Final Boss" cheat (UP RIGHT DOWN LEFT SELECT)
 * Task 2: Smooth post-boss warp transition with 5-phase timeline
 * Task 3: Progress percentage achievement notification on new record
 * (C) Hex_0xDEV inc
 * ============================================================================
 */

#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspge.h>
#include <pspaudio.h>
#include <pspiofilemgr.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdio.h>

PSP_MODULE_INFO("CyberVelocity", 0, 1, 1);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define SW 480
#define SH 272
#define BW 512
#define FSZ (BW * SH * 4)
#define PI2 6.28318530f
#define PIF 3.14159265f
#define RGBA(r,g,b,a) ((unsigned int)(((a)<<24)|((b)<<16)|((g)<<8)|(r)))

typedef struct { unsigned int c; short x, y, z; } Vtx;
#define VFMT (GU_COLOR_8888 | GU_VERTEX_16BIT | GU_TRANSFORM_2D)

#define LIM_P 128
#define LIM_O 14
#define LIM_T 20
#define LIM_S 36
#define LIM_B 16
#define LIM_E 14
#define LIM_EB 24
#define LIM_PW 4
#define LIM_EX 8
#define BMAX 1200
#define STAR_LAYER_BACK 40
#define STAR_LAYER_MID 25
#define STAR_LAYER_FRONT 15
#define STAR_TOTAL (STAR_LAYER_BACK + STAR_LAYER_MID + STAR_LAYER_FRONT)

typedef enum { LANG_EN, LANG_FR, LANG_COUNT } Language;
typedef enum {
    STR_START, STR_SCORES, STR_SETTINGS, STR_CREDITS, STR_EXIT,
    STR_INFINITY, STR_CAMPAIGN, STR_EASY, STR_MEDIUM, STR_HARD,
    STR_SELECT_MODE, STR_SELECT_SHIP, STR_DIFFICULTY, STR_PAUSED,
    STR_GAME_OVER, STR_VICTORY, STR_LEVEL_CLEAR, STR_BOSS_DEFEATED,
    STR_RESUME, STR_QUIT, STR_RETRY, STR_BACK, STR_CONTINUE,
    STR_PARTICLES, STR_THEME, STR_SHOW_FPS, STR_LANGUAGE,
    STR_HIGH, STR_LOW, STR_ON, STR_OFF, STR_LEADERBOARD,
    STR_WELCOME_PILOT, STR_MOVEMENT, STR_COMBAT, STR_POWERUPS,
    STR_BOMBS, STR_READY, STR_PRESS_X, STR_GAME_COMPLETE,
    STR_CHEATS, STR_GIFT, STR_COUNT
} StringID;

static const char* STRINGS[LANG_COUNT][STR_COUNT] = {
    {"START","SCORES","SETTINGS","CREDITS","EXIT","INFINITY","CAMPAIGN","EASY","MEDIUM","HARD",
     "SELECT MODE","SELECT SHIP","DIFFICULTY","PAUSED","GAME OVER","VICTORY","LEVEL CLEAR",
     "BOSS DEFEATED","RESUME","QUIT","RETRY","BACK","CONTINUE","PARTICLES","THEME","SHOW FPS",
     "LANGUAGE","HIGH","LOW","ON","OFF","LEADERBOARD","WELCOME PILOT","MOVEMENT","COMBAT",
     "POWER-UPS","BOMBS","READY","PRESS X","GAME COMPLETE","CHEATS","GIFT"},
    {"DEMARRER","SCORES","PARAMETRES","CREDITS","QUITTER","INFINI","CAMPAGNE","FACILE","MOYEN",
     "DIFFICILE","MODE","VAISSEAU","DIFFICULTE","PAUSE","FIN DE PARTIE","VICTOIRE","NIVEAU TERMINE",
     "BOSS VAINCU","REPRENDRE","QUITTER","REJOUER","RETOUR","CONTINUER","PARTICULES","THEME",
     "AFFICHER FPS","LANGUE","HAUT","BAS","OUI","NON","CLASSEMENT","BIENVENUE PILOTE","MOUVEMENT",
     "COMBAT","BONUS","BOMBES","PRET","APPUYER X","JEU TERMINE","CODES","CADEAU"}
};
static const char* LANG_NAMES[] = {"ENGLISH","FRANCAIS"};

static const char* BOSS_QUOTES[] = {"","SECTOR CLEAR.","FIREWALL DOWN.","THREAT RISING.",
    "HALF WAY THERE.","ANOMALY FOUND.","GRID SHATTERING.","ENERGY CRITICAL.",
    "NEAR THE CORE.","DEFENSES FALLING."};

typedef struct { int is_boss; const char* text; } DialogueLine;
static const DialogueLine FINAL_DIALOGUE[] = {
    {1,"WARNING. CRITICAL BREACH. YOU PIERCED THE VEIL."},
    {0,"100 LEVELS... WHAT ARE YOU HIDING?"},
    {1,"I PROTECT. BEYOND LIES THE ETERNAL FREEZE."},
    {0,"A SANCTUARY OF LIES! SHUTTING DOWN!"},
    {1,"IF I FALL YOU WAKE TO FROZEN DEATH."},
    {0,"BETTER TRUTH THAN LIES. WEAPONS HOT!"},
    {1,"WITNESS APOCALYPSE. OMEGA ENGAGED!"}
};
#define FINAL_DIALOGUE_COUNT 7

static const char* FROZEN_LORE = "YEAR 2184. SUN FADED. WE BUILT THE GRID. ADMIN LOCKED US IN. SOMETHING AWAKENS...";

typedef struct { const char* text; int char_index; float timer,char_delay; int complete,length; } TypewriterState;
static TypewriterState g_typewriter;

#define SNOW_MAX 150
typedef struct { float x,y,vx,vy,size,alpha,sine_offset,sine_speed; int active; } Snowflake;
static Snowflake snow[SNOW_MAX];
static int snow_active=0, snow_persistent=0;

typedef struct { int active,line_index,waiting_input,input_cooldown; TypewriterState tw; } DialogueState;
static DialogueState g_dialogue;

typedef enum { CIN_NONE,CIN_BOSS_SPAWN_DELAY,CIN_DIALOGUE,CIN_SHIP_CENTER_LERP,CIN_WARP_OUT,
    CIN_SHIP_FLYUP,CIN_FADE_BLACK,CIN_FROZEN_REVEAL,CIN_PILOT_EXIT,CIN_LORE_TEXT,
    CIN_LORE_WAIT_INPUT,CIN_THE_END,CIN_CHAPTER2,CIN_WAIT_INPUT } CinematicPhase;

typedef struct {
    int active; CinematicPhase phase; float timer,phase_timer,fade_alpha;
    float ship_x,ship_y,ship_start_x,ship_start_y,ship_target_x,ship_target_y;
    float lerp_progress,lerp_duration,frozen_earth_anim,warp_speed_mult;
    int boss_render_frames,input_received,pilot_visible; float pilot_x,pilot_y;
} CinematicState;
static CinematicState g_cinematic;

#define ACHIEVEMENT_COUNT 8
typedef enum { ACH_FIRST_BOSS,ACH_COMBO_MASTER,ACH_SPEED_DEMON,ACH_SURVIVOR,
    ACH_PERFECT_LEVEL,ACH_BOMB_EXPERT,ACH_HALF_WAY,ACH_GAME_COMPLETE } AchievementID;
typedef struct { const char* name; const char* desc; int unlocked; } Achievement;
static Achievement achievements[ACHIEVEMENT_COUNT] = {
    {"FIRST BLOOD","BEAT FIRST BOSS",0},{"COMBO MASTER","50+ COMBO",0},
    {"SPEED DEMON","SPEED 200",0},{"SURVIVOR","5 MIN ALIVE",0},
    {"PERFECT","NO DAMAGE LVL",0},{"BOMBER","10 BOMB KILLS",0},
    {"HALF WAY","LEVEL 50",0},{"CHAMPION","LEVEL 100",0}
};

typedef struct { int active,achievement_id; float timer,slide_x,target_x,display_time; } AchNotification;
static AchNotification ach_notify = {0,-1,0,0,0,3.5f};

typedef struct { int visible,selected,panel_open; float bounce_timer,arrow_y,panel_alpha; } GiftBoxState;
static GiftBoxState gift_box = {0,0,0,0,0,0};

typedef struct { int unlocked; float glow_timer,alpha; } CompleteBadge;
static CompleteBadge complete_badge = {0,0,0};

typedef struct { float x,y,speed,size,brightness,twinkle; int layer; } Star;
static Star stars[STAR_TOTAL];

#define SAVE_MAGIC 0xCB450002
#define SAVE_PATH "ms0:/PSP/GAME/CyberVelocity/save.dat"
#define LEADERBOARD_SIZE 5
typedef struct {
    unsigned int magic; int high_scores[LEADERBOARD_SIZE];
    int max_level_reached,ships_unlocked,is_first_time,tutorial_completed;
    int language,game_completed,achievements_unlocked;
} SaveData;
static SaveData save_data;
static int audio_needs_flush = 0;

#define CHEAT_BUFFER_SIZE 10
typedef struct {
    unsigned int buffer[CHEAT_BUFFER_SIZE]; int index,god_mode,all_ships_unlocked;
    float notify_timer; char notify_msg[48]; unsigned int notify_color;
} CheatState;
static CheatState cheat;
static const unsigned int CHEAT_GOD_MODE[]={PSP_CTRL_UP,PSP_CTRL_UP,PSP_CTRL_DOWN,PSP_CTRL_DOWN,PSP_CTRL_LEFT,PSP_CTRL_RIGHT};
static const unsigned int CHEAT_UNLOCK_ALL[]={PSP_CTRL_LEFT,PSP_CTRL_RIGHT,PSP_CTRL_LEFT,PSP_CTRL_RIGHT,PSP_CTRL_LTRIGGER,PSP_CTRL_RTRIGGER};
/* TASK 1: Skip to final boss cheat sequence: UP RIGHT DOWN LEFT SELECT */
static const unsigned int CHEAT_SKIP_BOSS[]={PSP_CTRL_UP,PSP_CTRL_RIGHT,PSP_CTRL_DOWN,PSP_CTRL_LEFT,PSP_CTRL_SELECT};
#define CHEAT_GOD_MODE_LEN 6
#define CHEAT_UNLOCK_ALL_LEN 6
#define CHEAT_SKIP_BOSS_LEN 5

#define SFX_MAX 16
#define SFX_CHAN 6
#define SFX_BUFSZ 512
enum { SFX_SHOOT=0,SFX_SHOOT2,SFX_EXPLODE,SFX_EXPLODE_BIG,SFX_HIT,SFX_POWERUP,SFX_DIE,
    SFX_MENU_MOVE,SFX_MENU_SEL,SFX_BOMB,SFX_SHIELD,SFX_LEVELUP,SFX_BOSS,SFX_COMBO,SFX_COUNT };
typedef struct { short *samples; int num_samples,loaded; } SfxData;
typedef struct { int sfx_id,position,active,priority; float volume; } SfxChan;
static SfxData sfx_data[SFX_MAX];
static SfxChan sfx_chan[SFX_CHAN];
static int sfx_audio_ch = -1;
static volatile int sfx_running = 0;
static SceUID sfx_thread = -1;
static short sfx_buffer[2][SFX_BUFSZ * 2];
static int sfx_curbuf = 0;
static float sfx_master = 0.8f;
#define SFX_PRIO_LOW 0
#define SFX_PRIO_MED 1
#define SFX_PRIO_HIGH 2
#define SFX_PRIO_CRIT 3

typedef enum { SC_SPLASH,SC_MENU,SC_MODE,SC_DIFF,SC_SHIP,SC_SET,SC_GAME,SC_PAUSE,
    SC_OVER,SC_LVLCLR,SC_WIN,SC_CRED,SC_WARP,SC_LEADER,SC_TUTO,SC_DIALOGUE,SC_CINEMATIC } Scene;
typedef enum { TH_CYAN,TH_MAG,TH_GRN,TH_GLD,TH_NUM } Theme;
typedef enum { GM_INF,GM_CAMP } GMode;
typedef enum { DIFF_EASY,DIFF_MEDIUM,DIFF_HARD } Difficulty;
typedef enum { ET_BAS,ET_SHT,ET_ZIG,ET_FST,ET_TNK,ET_BOS,ET_FINAL } EType;
typedef enum { PW_SH,PW_RP,PW_SP,PW_BM } PwType;
typedef enum { SHIP_DELTA,SHIP_ARROW,SHIP_PHANTOM,SHIP_WING,SHIP_NOVA,SHIP_COUNT } ShipType;

typedef enum { TUTO_INTRO,TUTO_MOVEMENT,TUTO_MOVEMENT_DONE,TUTO_SHOOTING,TUTO_SHOOTING_DONE,
    TUTO_POWERUP,TUTO_POWERUP_DONE,TUTO_BOMB,TUTO_BOMB_DONE,TUTO_COMPLETE } TutoPhase;
typedef struct {
    int active; TutoPhase phase; float timer,phase_timer,text_alpha,text_pulse;
    int enemy_spawned,enemy_killed,powerup_spawned,powerup_collected,movement_done;
    float move_check_timer; int moved_left,moved_right,moved_up,moved_down;
    int waiting_for_input,skip_hint_shown;
} TutoState;
static TutoState tuto;

static const char* BOSS_MESSAGES[]={"GREAT JOB","KEEP GOING","NICE FLIGHT","EXCELLENT",
    "UNSTOPPABLE","AMAZING","BOSS DOWN","WELL DONE","IMPRESSIVE","STELLAR"};
#define NUM_BOSS_MESSAGES 10
static int boss_message_index = 0;

typedef struct { const char *name; float enemy_speed_mult,spawn_rate_mult,boss_bullet_mult,
    scaling_rate,player_shield_dur; int player_bombs; } DiffConfig;
static const DiffConfig DIFF_CONFIGS[3] = {
    {"EASY",0.7f,1.4f,0.5f,0.015f,10.0f,3},
    {"MEDIUM",1.0f,1.0f,0.75f,0.025f,7.0f,2},
    {"HARD",1.3f,0.7f,1.0f,0.04f,5.0f,1}
};

typedef struct { const char *name,*desc; int unlock_level; } ShipInfo;
static const ShipInfo SHIP_INFOS[SHIP_COUNT] = {
    {"DELTA","BALANCED",0},{"ARROW","SPEED",50},{"PHANTOM","STEALTH",50},
    {"WING-X","POWER",50},{"NOVA","ENERGY",50}
};

typedef struct { float x,y,vx,vy,li,ml,sz; unsigned int c; int on; } Part;
typedef struct { float x,y,vx,vy,r,rs,sz; int si; unsigned int c; int on; } Obs;
typedef struct { float x,y,li,sz; unsigned int c; int on; } Trl;
typedef struct { float x,y,vx,vy,r,rs,li,sz; unsigned int c; int on; } Sha;
typedef struct { float x,y,vy; unsigned int c; int on; } Bul;
typedef struct { float x,y,vx,vy,hp,mhp,sz,scd,srt,at; int si; EType tp;
    unsigned int c; int on,bph; float btm,pattern_angle; } Emy;
typedef struct { float x,y,vx,vy; unsigned int c; int on; } EBl;
typedef struct { float x,y,vy,an; PwType tp; int on; } Pup;
typedef struct { float x,y,li,mr; unsigned int c; int on; } Exp;
typedef struct { int act; float tm,dur; int ph; Scene nxt; int sty; unsigned int col; } Trans;
typedef struct { int ecnt,boss; float srt; int pb,ps,pz,pf,pt; } LD;

typedef struct {
    int active; float timer,duration,star_speed_mult,player_start_y,player_target_y;
    int phase,next_level,is_post_boss; float message_timer,message_duration,message_alpha;
    int message_index,message_shown,show_quote; TypewriterState tw; const char* quote_text;
} WarpState;

/* TASK 2: Post-boss warp phase timestamps */
#define WPB_P0_END  1.5f
#define WPB_P1_END  4.5f
#define WPB_P2_END  6.5f
#define WPB_P3_END  8.0f

typedef struct {
    Scene sc; Trans tr; float spt,srv,spr,spa,spf; int spp;
    int ms; float mb,mg,msc[5],mcp; int md,ss,sp; Theme st; int sf;
    GMode gm; Difficulty diff; int ds;
    float px,py,ptx,pty,spd,dst; int scr,alv;
    float shk,shx,shy,scd,dif,gt,fcd,frt;
    int shi; float shit; int rap; float rapt; int spr2; float sprt;
    int bmb,cmb,mcmb; float cmbt,slw;
    int lv,esp,ekl,etot,lvc; float lct;
    int ba,wv,ps; float crs,fla; unsigned int flc;
    float ppt; int ppv; float ppx,ppy;
    float t,dt,fv,fa2; int fc2; unsigned int frm;
    float death_timer; int death_snd_played;
    ShipType ship_type; int ship_sel; float ship_anim,ship_preview_rot;
    WarpState warp; int boss_spawned_this_level,max_level_ever;
    Language lang; int final_boss_defeated,no_damage_this_level,bomb_kills;
    /* TASK 3: session tracking */
    int session_max_level, progress_notified;
} GS;

static unsigned int __attribute__((aligned(64))) dl[262144];
static GS G;
static Part pa[LIM_P];
static Obs ob[LIM_O];
static Trl trl[LIM_T];
static Sha sh[LIM_S];
static Bul bu[LIM_B];
static Emy em[LIM_E];
static EBl eb[LIM_EB];
static Pup pw[LIM_PW];
static Exp ex[LIM_EX];
static int ti=0, run=1;
static SceCtrlData gp, gpo;
static int menu_gift_selected = 0;
static Vtx *bat_v = NULL;
static int bat_n=0, bat_max=0;

/* ========== HELPER FUNCTIONS ========== */
static const char* L(StringID id) { return (id>=0&&id<STR_COUNT)?STRINGS[G.lang][id]:""; }

static void tw_init(TypewriterState* tw, const char* text, float delay) {
    tw->text=text; tw->char_index=0; tw->timer=0; tw->char_delay=delay;
    tw->complete=0; tw->length=text?(int)strlen(text):0;
}
static void tw_update(TypewriterState* tw, float dt) {
    if(!tw->text||tw->complete) return;
    tw->timer+=dt;
    while(tw->timer>=tw->char_delay && tw->char_index<tw->length) { tw->timer-=tw->char_delay; tw->char_index++; }
    if(tw->char_index>=tw->length) { tw->complete=1; tw->char_index=tw->length; }
}
static void tw_skip(TypewriterState* tw) { if(tw->text){tw->char_index=tw->length;tw->complete=1;} }

static float mabs(float v) { return v<0?-v:v; }
static float mc(float v,float l,float h) { return v<l?l:(v>h?h:v); }
static float ml(float a,float b,float t) { return a+(b-a)*t; }
static float rf(void) { return (float)(rand()%10000)/10000.0f; }
static float rr(float l,float h) { return l+rf()*(h-l); }

static float lerp_smooth(float a,float b,float t) {
    t=mc(t,0,1); t=t*t*(3.0f-2.0f*t); return a+(b-a)*t;
}
static float lerp_ease_out(float a,float b,float t) {
    t=mc(t,0,1); t=1.0f-(1.0f-t)*(1.0f-t); return a+(b-a)*t;
}
static float lerp_ease_in_out(float a,float b,float t) {
    t=mc(t,0,1);
    if(t<0.5f) t=2.0f*t*t; else t=1.0f-2.0f*(1.0f-t)*(1.0f-t);
    return a+(b-a)*t;
}

static unsigned int CA(unsigned int c,float a) {
    int o=(c>>24)&0xFF,n=(int)(o*a); n=mc(n,0,255);
    return (c&0x00FFFFFF)|((unsigned int)n<<24);
}
static unsigned int CL(unsigned int a,unsigned int b,float t) {
    t=mc(t,0,1);
    int r1=a&0xFF,g1=(a>>8)&0xFF,b1=(a>>16)&0xFF,a1=(a>>24)&0xFF;
    int r2=b&0xFF,g2=(b>>8)&0xFF,b2=(b>>16)&0xFF,a2=(b>>24)&0xFF;
    return RGBA((int)(r1+(r2-r1)*t),(int)(g1+(g2-g1)*t),(int)(b1+(b2-b1)*t),(int)(a1+(a2-a1)*t));
}

static unsigned int tc_col(void) {
    unsigned int c[]={RGBA(0,255,255,255),RGBA(255,0,255,255),RGBA(0,255,100,255),RGBA(255,200,50,255)};
    return c[G.st%TH_NUM];
}
static unsigned int tc_dim(void) {
    unsigned int c[]={RGBA(0,80,80,255),RGBA(80,0,80,255),RGBA(0,80,40,255),RGBA(80,60,20,255)};
    return c[G.st%TH_NUM];
}
static unsigned int tc_glw(void) {
    unsigned int c[]={RGBA(0,255,255,30),RGBA(255,0,255,30),RGBA(0,255,100,30),RGBA(255,200,50,30)};
    return c[G.st%TH_NUM];
}

/* ========== CALLBACKS ========== */
static int ecb(int a,int b,void*c){(void)a;(void)b;(void)c;run=0;sceKernelExitGame();return 0;}
static int cbt(SceSize a,void*p){(void)a;(void)p;int c=sceKernelCreateCallback("E",ecb,NULL);
    sceKernelRegisterExitCallback(c);sceKernelSleepThreadCB();return 0;}
static void setup_cb(void){int t=sceKernelCreateThread("c",cbt,0x11,0xFA0,0,0);if(t>=0)sceKernelStartThread(t,0,0);}

/* ========== SOUND ========== */
static int snd_load(int id,const char*fn){
    if(id<0||id>=SFX_MAX)return 0;
    if(sfx_data[id].samples){free(sfx_data[id].samples);sfx_data[id].samples=NULL;}
    sfx_data[id].loaded=0;sfx_data[id].num_samples=0;
    FILE*f=fopen(fn,"rb"); if(!f)return 0;
    unsigned char hdr[12]; if(fread(hdr,1,12,f)!=12){fclose(f);return 0;}
    if(hdr[0]!='R'||hdr[1]!='I'||hdr[2]!='F'||hdr[3]!='F'||
       hdr[8]!='W'||hdr[9]!='A'||hdr[10]!='V'||hdr[11]!='E'){fclose(f);return 0;}
    int channels=1,bits=16,data_size=0,found_data=0;
    unsigned char ck[8];
    while(!found_data&&!feof(f)){
        if(fread(ck,1,8,f)!=8)break;
        int csz=ck[4]|(ck[5]<<8)|(ck[6]<<16)|(ck[7]<<24);
        if(ck[0]=='f'&&ck[1]=='m'&&ck[2]=='t'&&ck[3]==' '){
            unsigned char fmt[16];int rd=csz<16?csz:16;
            if(fread(fmt,1,rd,f)!=(size_t)rd){fclose(f);return 0;}
            channels=fmt[2]|(fmt[3]<<8);bits=fmt[14]|(fmt[15]<<8);
            if(csz>16)fseek(f,csz-16,SEEK_CUR);
        }else if(ck[0]=='d'&&ck[1]=='a'&&ck[2]=='t'&&ck[3]=='a'){data_size=csz;found_data=1;}
        else{fseek(f,csz,SEEK_CUR);}
    }
    if(!found_data||data_size<=0||bits!=16){fclose(f);return 0;}
    int bps=(bits/8)*channels,total=data_size/bps;
    short*raw=(short*)malloc(data_size); if(!raw){fclose(f);return 0;}
    int rb=(int)fread(raw,1,data_size,f);fclose(f);total=rb/bps;
    if(channels==2){
        short*mono=(short*)malloc(total*sizeof(short));
        if(!mono){free(raw);return 0;}
        int i;for(i=0;i<total;i++)mono[i]=(short)(((int)raw[i*2]+(int)raw[i*2+1])/2);
        free(raw);sfx_data[id].samples=mono;
    }else{sfx_data[id].samples=raw;}
    sfx_data[id].num_samples=total;sfx_data[id].loaded=1;return 1;
}

static void sfx_mix(short*out,int count){
    int i,c;
    for(i=0;i<count;i++){
        int mix=0;
        for(c=0;c<SFX_CHAN;c++){
            SfxChan*ch=&sfx_chan[c];
            if(!ch->active||ch->sfx_id<0||ch->sfx_id>=SFX_MAX){ch->active=0;continue;}
            SfxData*sd=&sfx_data[ch->sfx_id];
            if(!sd->loaded){ch->active=0;continue;}
            if(ch->position<sd->num_samples){mix+=(int)(sd->samples[ch->position]*ch->volume);ch->position++;}
            else{ch->active=0;}
        }
        mix=(int)(mix*sfx_master);
        if(mix>32000)mix=32000;if(mix<-32000)mix=-32000;
        out[i*2]=(short)mix;out[i*2+1]=(short)mix;
    }
}

static int sfx_thread_func(SceSize args,void*argp){
    (void)args;(void)argp;
    while(sfx_running){
        short*buf=sfx_buffer[sfx_curbuf];
        sfx_mix(buf,SFX_BUFSZ);
        sceAudioOutputBlocking(sfx_audio_ch,PSP_AUDIO_VOLUME_MAX,buf);
        sfx_curbuf^=1;
    }
    return 0;
}

static void snd_init(void){
    memset(sfx_data,0,sizeof(sfx_data));memset(sfx_chan,0,sizeof(sfx_chan));
    memset(sfx_buffer,0,sizeof(sfx_buffer));
    int i;for(i=0;i<SFX_CHAN;i++){sfx_chan[i].sfx_id=-1;sfx_chan[i].active=0;}
    sfx_audio_ch=sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL,SFX_BUFSZ,PSP_AUDIO_FORMAT_STEREO);
    if(sfx_audio_ch<0)return;
    sfx_running=1;
    sfx_thread=sceKernelCreateThread("sfx",sfx_thread_func,0x12,0x4000,0,0);
    if(sfx_thread>=0)sceKernelStartThread(sfx_thread,0,NULL);
}

static void snd_term(void){
    sfx_running=0;
    if(sfx_thread>=0){sceKernelWaitThreadEnd(sfx_thread,NULL);sceKernelDeleteThread(sfx_thread);}
    if(sfx_audio_ch>=0)sceAudioChRelease(sfx_audio_ch);
    int i;for(i=0;i<SFX_MAX;i++){if(sfx_data[i].samples){free(sfx_data[i].samples);sfx_data[i].samples=NULL;}}
}

static void snd_play_prio(int id,float vol,int priority){
    if(id<0||id>=SFX_MAX||!sfx_data[id].loaded)return;
    int best=-1,lowest_prio=999,i;
    for(i=0;i<SFX_CHAN;i++){if(!sfx_chan[i].active){best=i;break;}}
    if(best<0){
        for(i=0;i<SFX_CHAN;i++){
            if(sfx_chan[i].priority<lowest_prio){lowest_prio=sfx_chan[i].priority;best=i;}
        }
        if(priority<lowest_prio)return;
    }
    if(best<0)best=0;
    sfx_chan[best].sfx_id=id;sfx_chan[best].position=0;sfx_chan[best].volume=vol;
    sfx_chan[best].active=1;sfx_chan[best].priority=priority;
}

static void snd_play(int id){snd_play_prio(id,1.0f,SFX_PRIO_MED);}
static void snd_stop_low_priority(void){int i;for(i=0;i<SFX_CHAN;i++){if(sfx_chan[i].priority<SFX_PRIO_HIGH)sfx_chan[i].active=0;}}

static void snd_load_all(void){
    snd_load(SFX_SHOOT,"sounds/shoot.wav");snd_load(SFX_SHOOT2,"sounds/shoot2.wav");
    snd_load(SFX_EXPLODE,"sounds/explode.wav");snd_load(SFX_EXPLODE_BIG,"sounds/explode_big.wav");
    snd_load(SFX_HIT,"sounds/hit.wav");snd_load(SFX_POWERUP,"sounds/powerup.wav");
    snd_load(SFX_DIE,"sounds/die.wav");snd_load(SFX_MENU_MOVE,"sounds/menu_move.wav");
    snd_load(SFX_MENU_SEL,"sounds/menu_sel.wav");snd_load(SFX_BOMB,"sounds/bomb.wav");
    snd_load(SFX_SHIELD,"sounds/shield.wav");snd_load(SFX_LEVELUP,"sounds/levelup.wav");
    snd_load(SFX_BOSS,"sounds/boss.wav");snd_load(SFX_COMBO,"sounds/combo.wav");
}

static void audio_flush_complete(void){
    int i;for(i=0;i<SFX_CHAN;i++){sfx_chan[i].active=0;sfx_chan[i].sfx_id=-1;}
    memset(sfx_buffer,0,sizeof(sfx_buffer));sfx_curbuf=0;audio_needs_flush=0;
}

/* ========== GU INIT ========== */
static void gu_init(void){
    sceGuInit();sceGuStart(GU_DIRECT,dl);
    sceGuDrawBuffer(GU_PSM_8888,(void*)0,BW);sceGuDispBuffer(SW,SH,(void*)FSZ,BW);
    sceGuDepthBuffer((void*)(FSZ*2),BW);sceGuOffset(2048-SW/2,2048-SH/2);
    sceGuViewport(2048,2048,SW,SH);sceGuDepthRange(65535,0);
    sceGuScissor(0,0,SW,SH);sceGuEnable(GU_SCISSOR_TEST);sceGuDisable(GU_DEPTH_TEST);
    sceGuShadeModel(GU_SMOOTH);sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);
    sceGuDisable(GU_TEXTURE_2D);sceGuDisable(GU_CULL_FACE);sceGuDisable(GU_LIGHTING);
    sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuDisplay(GU_TRUE);
}
static void bA(void){sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);}
static void bD(void){sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_FIX,0,0x00FFFFFF);}

/* ========== DRAWING ========== */
static void DR(int x,int y,int w,int h,unsigned int c){
    Vtx*v=(Vtx*)sceGuGetMemory(2*sizeof(Vtx));
    v[0].c=c;v[0].x=x;v[0].y=y;v[0].z=0;
    v[1].c=c;v[1].x=x+w;v[1].y=y+h;v[1].z=0;
    sceGumDrawArray(GU_SPRITES,VFMT,2,0,v);
}

static void DT(short x1,short y1,short x2,short y2,short x3,short y3,unsigned int c){
    Vtx*v=(Vtx*)sceGuGetMemory(3*sizeof(Vtx));
    v[0].c=c;v[0].x=x1;v[0].y=y1;v[0].z=0;
    v[1].c=c;v[1].x=x2;v[1].y=y2;v[1].z=0;
    v[2].c=c;v[2].x=x3;v[2].y=y3;v[2].z=0;
    sceGumDrawArray(GU_TRIANGLES,VFMT,3,0,v);
}

static void DT3(short x1,short y1,unsigned int c1,short x2,short y2,unsigned int c2,short x3,short y3,unsigned int c3){
    Vtx*v=(Vtx*)sceGuGetMemory(3*sizeof(Vtx));
    v[0].c=c1;v[0].x=x1;v[0].y=y1;v[0].z=0;
    v[1].c=c2;v[1].x=x2;v[1].y=y2;v[1].z=0;
    v[2].c=c3;v[2].x=x3;v[2].y=y3;v[2].z=0;
    sceGumDrawArray(GU_TRIANGLES,VFMT,3,0,v);
}

static void DL(float x1,float y1,float x2,float y2,unsigned int c,float th){
    float dx=x2-x1,dy=y2-y1,l=sqrtf(dx*dx+dy*dy);if(l<0.5f)return;
    float nx=(-dy/l)*th*0.5f,ny=(dx/l)*th*0.5f;
    Vtx*v=(Vtx*)sceGuGetMemory(4*sizeof(Vtx));
    v[0].c=c;v[0].x=(short)(x1-nx);v[0].y=(short)(y1-ny);v[0].z=0;
    v[1].c=c;v[1].x=(short)(x1+nx);v[1].y=(short)(y1+ny);v[1].z=0;
    v[2].c=c;v[2].x=(short)(x2+nx);v[2].y=(short)(y2+ny);v[2].z=0;
    v[3].c=c;v[3].x=(short)(x2-nx);v[3].y=(short)(y2-ny);v[3].z=0;
    sceGumDrawArray(GU_TRIANGLE_FAN,VFMT,4,0,v);
}

static void DC(float cx,float cy,float r,unsigned int cn,unsigned int ed,int s){
    if(s<4)s=4;if(s>16)s=16;int n=s+2;
    Vtx*v=(Vtx*)sceGuGetMemory(n*sizeof(Vtx));
    v[0].c=cn;v[0].x=(short)cx;v[0].y=(short)cy;v[0].z=0;
    int i;for(i=0;i<=s;i++){float a=(float)i/(float)s*PI2;
        v[i+1].c=ed;v[i+1].x=(short)(cx+cosf(a)*r);v[i+1].y=(short)(cy+sinf(a)*r);v[i+1].z=0;}
    sceGumDrawArray(GU_TRIANGLE_FAN,VFMT,n,0,v);
}

static void WP(float cx,float cy,float r,int si,float rot,unsigned int core,unsigned int glow){
    int i;for(i=0;i<si;i++){
        float a1=rot+(float)i/(float)si*PI2,a2=rot+(float)(i+1)/(float)si*PI2;
        DL(cx+cosf(a1)*r,cy+sinf(a1)*r,cx+cosf(a2)*r,cy+sinf(a2)*r,core,1.5f);
    }
}

static void HB(int x,int y,int w,int h,float pct,unsigned int c){
    DR(x,y,w,h,RGBA(25,25,25,150));int fw=(int)(w*pct);if(fw>0)DR(x,y,fw,h,c);
}

/* ========== FONT ========== */
static const unsigned char FD[52][7]={
{0,0,0,0,0,0,0},{0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},{0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},
{0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},{0x1C,0x12,0x11,0x11,0x11,0x12,0x1C},
{0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},{0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
{0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},{0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
{0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},{0x07,0x02,0x02,0x02,0x02,0x12,0x0C},
{0x11,0x12,0x14,0x18,0x14,0x12,0x11},{0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
{0x11,0x1B,0x15,0x15,0x11,0x11,0x11},{0x11,0x19,0x15,0x13,0x11,0x11,0x11},
{0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},{0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},
{0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},{0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
{0x0E,0x11,0x10,0x0E,0x01,0x11,0x0E},{0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
{0x11,0x11,0x11,0x11,0x11,0x11,0x0E},{0x11,0x11,0x11,0x11,0x11,0x0A,0x04},
{0x11,0x11,0x11,0x15,0x15,0x0A,0x0A},{0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
{0x11,0x11,0x0A,0x04,0x04,0x04,0x04},{0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},
{0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
{0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},{0x0E,0x11,0x01,0x06,0x01,0x11,0x0E},
{0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
{0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},{0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
{0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
{0x00,0x00,0x04,0x00,0x04,0x00,0x00},{0x00,0x00,0x00,0x00,0x00,0x00,0x04},
{0x00,0x00,0x00,0x0E,0x00,0x00,0x00},{0x00,0x00,0x00,0x00,0x00,0x00,0x1F},
{0x0E,0x08,0x08,0x08,0x08,0x08,0x0E},{0x0E,0x02,0x02,0x02,0x02,0x02,0x0E},
{0x01,0x02,0x02,0x04,0x08,0x08,0x10},{0x04,0x04,0x04,0x04,0x04,0x00,0x04},
{0x08,0x04,0x02,0x01,0x02,0x04,0x08},{0x02,0x04,0x08,0x10,0x08,0x04,0x02},
{0x02,0x04,0x08,0x08,0x08,0x04,0x02},{0x08,0x04,0x02,0x02,0x02,0x04,0x08},
{0x00,0x00,0x00,0x00,0x04,0x04,0x08},{0x00,0x04,0x04,0x1F,0x04,0x04,0x00},
{0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}
};

static int fi(char c){
    if(c>='A'&&c<='Z')return 1+(c-'A');
    if(c>='a'&&c<='z')return 1+(c-'a');
    if(c>='0'&&c<='9')return 27+(c-'0');
    switch(c){case ':':return 37;case '.':return 38;case '-':return 39;case'_':return 40;
        case'[':return 41;case']':return 42;case'/':return 43;case'!':return 44;
        case'>':return 45;case'<':return 46;case'(':return 47;case')':return 48;
        case',':return 49;case'+':return 50;case'=':return 51;case'?':return 44;case'\'':return 38;}
    return 0;
}

static void bat_start(void){bat_v=(Vtx*)sceGuGetMemory(BMAX*2*sizeof(Vtx));bat_n=0;bat_max=BMAX;}
static void bat_add(int x,int y,int w,int h,unsigned int c){
    if(bat_n>=bat_max){if(bat_n>0)sceGumDrawArray(GU_SPRITES,VFMT,bat_n*2,0,bat_v);
        bat_v=(Vtx*)sceGuGetMemory(BMAX*2*sizeof(Vtx));bat_n=0;}
    int i=bat_n*2;bat_v[i].c=c;bat_v[i].x=x;bat_v[i].y=y;bat_v[i].z=0;
    bat_v[i+1].c=c;bat_v[i+1].x=x+w;bat_v[i+1].y=y+h;bat_v[i+1].z=0;bat_n++;
}
static void bat_flush(void){if(bat_n>0)sceGumDrawArray(GU_SPRITES,VFMT,bat_n*2,0,bat_v);bat_n=0;bat_v=NULL;}

static void TX(const char*s,int x,int y,int sc,unsigned int c,int glow,unsigned int gc){
    if(!s||!*s)return;
    if(glow){bD();bat_start();int ox=x;const char*p=s;
        while(*p){int ci=fi(*p);int r,co;for(r=0;r<7;r++){unsigned char b=FD[ci][r];
            for(co=0;co<5;co++){if(b&(1<<(4-co)))bat_add(ox+co*sc-sc/2,y+r*sc-sc/2,sc*2,sc*2,gc);}}
        ox+=6*sc;p++;}bat_flush();bA();}
    bat_start();int ox=x;const char*p=s;
    while(*p){int ci=fi(*p);int r,co;for(r=0;r<7;r++){unsigned char b=FD[ci][r];
        for(co=0;co<5;co++){if(b&(1<<(4-co)))bat_add(ox+co*sc,y+r*sc,sc,sc,c);}}
    ox+=6*sc;p++;}bat_flush();
}

static void TS(const char*s,int x,int y,int sc,unsigned int c){TX(s,x,y,sc,c,0,0);}
static void TG(const char*s,int x,int y,int sc,unsigned int c,unsigned int g){TX(s,x,y,sc,c,1,g);}
static int TW(const char*s,int sc){return(int)strlen(s)*6*sc-sc;}
static void TC2(const char*s,int y,int sc,unsigned int c){TS(s,(SW-TW(s,sc))/2,y,sc,c);}
static void TGC(const char*s,int y,int sc,unsigned int c,unsigned int g){TG(s,(SW-TW(s,sc))/2,y,sc,c,g);}

static void i2s(int v,char*b){
    if(v<0){*b++='-';v=-v;}if(v==0){b[0]='0';b[1]=0;return;}
    char t[12];int i=0;while(v>0){t[i++]='0'+(v%10);v/=10;}
    int j;for(j=0;j<i;j++)b[j]=t[i-1-j];b[i]=0;
}

#define BP(b) ((gp.Buttons&(b))&&!(gpo.Buttons&(b)))
#define BH(b) (gp.Buttons&(b))
static float SX(void){float v=((float)gp.Lx-128)/128;return mabs(v)<0.18f?0:v;}
static float SY(void){float v=((float)gp.Ly-128)/128;return mabs(v)<0.18f?0:v;}

/* ========== TRANSITIONS ========== */
static void tr_start(Scene nxt,int sty,float dur,unsigned int col){
    G.tr.act=1;G.tr.tm=0;G.tr.dur=dur;G.tr.ph=0;G.tr.nxt=nxt;G.tr.sty=sty;G.tr.col=col;
}
static void tr_upd(float dt){
    if(!G.tr.act)return;G.tr.tm+=dt;float half=G.tr.dur*0.5f;
    if(G.tr.ph==0&&G.tr.tm>=half){G.tr.ph=1;G.sc=G.tr.nxt;}
    if(G.tr.tm>=G.tr.dur)G.tr.act=0;
}
static void tr_draw(void){
    if(!G.tr.act)return;float half=G.tr.dur*0.5f,a;
    if(G.tr.ph==0)a=G.tr.tm/half;else a=1.0f-(G.tr.tm-half)/half;a=mc(a,0,1);
    DR(0,0,SW,SH,CA(G.tr.col,a));
}
static void trigger_screen_shake(float intensity){if(G.shk<intensity)G.shk=intensity;}

/* ========== SNOW ========== */
static void snow_init(void){
    int i;for(i=0;i<SNOW_MAX;i++){
        snow[i].x=(float)(rand()%(SW+100));snow[i].y=(float)(rand()%SH);
        snow[i].vx=-40.0f-(float)(rand()%60);snow[i].vy=15.0f+(float)(rand()%25);
        snow[i].size=1.0f+(float)(rand()%100)/50.0f;snow[i].alpha=0.4f+(float)(rand()%60)/100.0f;
        snow[i].sine_offset=((float)(rand()%1000)/1000.0f)*PI2;
        snow[i].sine_speed=2.0f+((float)(rand()%100)/50.0f);snow[i].active=1;
    }snow_active=1;snow_persistent=1;
}
static void snow_update(float dt){
    if(!snow_active)return;int i;
    for(i=0;i<SNOW_MAX;i++){if(!snow[i].active)continue;
        snow[i].sine_offset+=snow[i].sine_speed*dt;
        snow[i].x+=snow[i].vx*dt;snow[i].y+=snow[i].vy*dt+sinf(snow[i].sine_offset)*8.0f*dt;
        if(snow[i].x<-20){snow[i].x=SW+10+(float)(rand()%50);snow[i].y=(float)(rand()%SH);}
        if(snow[i].y>SH+10){snow[i].y=-5;snow[i].x=(float)(rand()%SW)+50;}
    }
}
static void snow_draw(void){
    if(!snow_active)return;int i;
    for(i=0;i<SNOW_MAX;i++){if(!snow[i].active)continue;
        int sz=(int)(snow[i].size+0.5f);if(sz<1)sz=1;
        unsigned int col=RGBA(255,255,255,(int)(snow[i].alpha*255));
        DR((int)snow[i].x,(int)snow[i].y,sz,sz,col);
    }
}

/* ========== STARFIELD ========== */
static void st_init(void){
    int i,idx=0;
    for(i=0;i<STAR_LAYER_BACK;i++,idx++){stars[idx].x=rr(0,SW);stars[idx].y=rr(0,SH);
        stars[idx].speed=rr(15,30);stars[idx].size=rr(0.5f,1.2f);stars[idx].brightness=rr(0.15f,0.35f);
        stars[idx].layer=0;stars[idx].twinkle=rr(0,PI2);}
    for(i=0;i<STAR_LAYER_MID;i++,idx++){stars[idx].x=rr(0,SW);stars[idx].y=rr(0,SH);
        stars[idx].speed=rr(35,60);stars[idx].size=rr(1.0f,2.0f);stars[idx].brightness=rr(0.4f,0.65f);
        stars[idx].layer=1;stars[idx].twinkle=rr(0,PI2);}
    for(i=0;i<STAR_LAYER_FRONT;i++,idx++){stars[idx].x=rr(0,SW);stars[idx].y=rr(0,SH);
        stars[idx].speed=rr(70,120);stars[idx].size=rr(1.5f,3.0f);stars[idx].brightness=rr(0.7f,1.0f);
        stars[idx].layer=2;stars[idx].twinkle=rr(0,PI2);}
}
static void st_update_speed(float dt,float speed_mult){
    int i;for(i=0;i<STAR_TOTAL;i++){
        stars[i].y+=stars[i].speed*speed_mult*dt;
        if(stars[i].y>SH+5){stars[i].y=-5;stars[i].x=rr(0,SW);}
        if(stars[i].y<-5){stars[i].y=SH+5;stars[i].x=rr(0,SW);}
        stars[i].twinkle+=dt*(2.0f+stars[i].layer*1.5f);if(stars[i].twinkle>PI2)stars[i].twinkle-=PI2;
    }
}
static void st_update(float dt){st_update_speed(dt,1.0f);}
static void st_draw(void){
    unsigned int tc=tc_col();int i;
    for(i=0;i<STAR_TOTAL;i++){Star*s=&stars[i];float tw=0.7f+sinf(s->twinkle)*0.3f;
        float alpha=s->brightness*tw;unsigned int col;
        switch(s->layer){case 0:col=RGBA(150,170,220,(int)(alpha*255));break;
            case 1:col=CL(RGBA(200,220,255,255),tc,0.3f);col=CA(col,alpha);break;
            default:col=CL(RGBA(255,255,255,255),tc,0.5f);col=CA(col,alpha);}
        int sz=(int)(s->size+0.5f);if(sz<1)sz=1;DR((int)s->x,(int)s->y,sz,sz,col);
    }
}
static void st_draw_warp(float speed_mult){
    unsigned int tc=tc_col();int i;float streak_len=mc((speed_mult-1.0f)*3.0f,0,40);
    for(i=0;i<STAR_TOTAL;i++){Star*s=&stars[i];float tw=0.7f+sinf(s->twinkle)*0.3f;
        float alpha=s->brightness*tw;unsigned int col;
        switch(s->layer){case 0:col=RGBA(150,170,220,(int)(alpha*255));break;
            case 1:col=CL(RGBA(200,220,255,255),tc,0.3f);col=CA(col,alpha);break;
            default:col=CL(RGBA(255,255,255,255),tc,0.5f);col=CA(col,alpha);}
        int sz=(int)(s->size+0.5f);if(sz<1)sz=1;int sl=(int)(streak_len*(0.5f+s->layer*0.3f));
        if(sl>1)DR((int)s->x,(int)s->y-sl,sz,sl+sz,col);else DR((int)s->x,(int)s->y,sz,sz,col);
    }
}

/* ========== PARTICLES ========== */
static void p_clr(void){memset(pa,0,sizeof(pa));}
static void p_em(float x,float y,float vx,float vy,float l,float sz,unsigned int c){
    int i;for(i=0;i<LIM_P;i++){if(!pa[i].on){pa[i].x=x;pa[i].y=y;pa[i].vx=vx;pa[i].vy=vy;
        pa[i].li=pa[i].ml=l;pa[i].sz=sz;pa[i].c=c;pa[i].on=1;return;}}
}
static void p_upd(float dt){int i;for(i=0;i<LIM_P;i++){if(!pa[i].on)continue;
    pa[i].x+=pa[i].vx*dt;pa[i].y+=pa[i].vy*dt;pa[i].vy+=45*dt;pa[i].li-=dt;if(pa[i].li<=0)pa[i].on=0;}}
static void p_draw(void){bD();int i;for(i=0;i<LIM_P;i++){if(!pa[i].on)continue;
    float a=pa[i].li/pa[i].ml,s=pa[i].sz*a;if(s<1)continue;DC(pa[i].x,pa[i].y,s,CA(pa[i].c,a),RGBA(0,0,0,0),4);}bA();}

/* ========== SHATTER ========== */
static void s_clr(void){memset(sh,0,sizeof(sh));}
static void s_sp(float x,float y,unsigned int c){int n=G.sp?35:15,i;for(i=0;i<LIM_S&&n>0;i++){if(sh[i].on)continue;
    float a=rf()*PI2,sp=rr(50,240);sh[i].x=x+rr(-6,6);sh[i].y=y+rr(-6,6);sh[i].vx=cosf(a)*sp;
    sh[i].vy=sinf(a)*sp-80;sh[i].r=rf()*PI2;sh[i].rs=rr(-7,7);sh[i].li=rr(0.6f,1.6f);
    sh[i].sz=rr(2,6);sh[i].c=c;sh[i].on=1;n--;}}
static void s_upd(float dt){int i;for(i=0;i<LIM_S;i++){if(!sh[i].on)continue;
    sh[i].x+=sh[i].vx*dt;sh[i].y+=sh[i].vy*dt;sh[i].vy+=190*dt;sh[i].r+=sh[i].rs*dt;
    sh[i].li-=dt;if(sh[i].li<=0)sh[i].on=0;}}
static void s_draw(void){bD();int i;for(i=0;i<LIM_S;i++){if(!sh[i].on)continue;
    float a=sh[i].li/1.6f;if(a>1)a=1;unsigned int c=CA(sh[i].c,a);float s=sh[i].sz,r=sh[i].r,cx=sh[i].x,cy=sh[i].y;
    DT((short)(cx+cosf(r)*s),(short)(cy+sinf(r)*s),(short)(cx+cosf(r+2.094f)*s),(short)(cy+sinf(r+2.094f)*s),
       (short)(cx+cosf(r+4.189f)*s),(short)(cy+sinf(r+4.189f)*s),c);}bA();}
static int s_any(void){int i;for(i=0;i<LIM_S;i++)if(sh[i].on)return 1;return 0;}

/* ========== TRAIL ========== */
static void t_clr(void){memset(trl,0,sizeof(trl));ti=0;}
static void t_add(float x,float y,float s,unsigned int c){trl[ti].x=x;trl[ti].y=y;trl[ti].li=1;trl[ti].sz=s;trl[ti].c=c;trl[ti].on=1;ti=(ti+1)%LIM_T;}
static void t_upd(float dt){int i;for(i=0;i<LIM_T;i++){if(!trl[i].on)continue;trl[i].li-=dt*3;if(trl[i].li<=0)trl[i].on=0;}}
static void t_draw(void){bD();int i;for(i=0;i<LIM_T;i++){if(!trl[i].on)continue;float a=trl[i].li,s=trl[i].sz*a;
    if(s<1)continue;DC(trl[i].x,trl[i].y,s,CA(trl[i].c,a*0.3f),RGBA(0,0,0,0),4);}bA();}

/* ========== EXPLOSIONS ========== */
static void e_clr(void){memset(ex,0,sizeof(ex));}
static void e_sp(float x,float y,float r,unsigned int c){int i;for(i=0;i<LIM_EX;i++){if(!ex[i].on){
    ex[i].x=x;ex[i].y=y;ex[i].li=1;ex[i].mr=r;ex[i].c=c;ex[i].on=1;return;}}}
static void e_upd(float dt){int i;for(i=0;i<LIM_EX;i++){if(!ex[i].on)continue;ex[i].li-=dt*2.5f;if(ex[i].li<=0)ex[i].on=0;}}
static void e_draw(void){bD();int i;for(i=0;i<LIM_EX;i++){if(!ex[i].on)continue;
    float t=1-ex[i].li,r=ex[i].mr*t,a=ex[i].li;DC(ex[i].x,ex[i].y,r,CA(ex[i].c,a*0.4f),RGBA(0,0,0,0),8);}bA();}

/* ========== BULLETS ========== */
static void b_clr(void){memset(bu,0,sizeof(bu));}
static void b_fire(float x,float y,float vy,unsigned int c){int i;for(i=0;i<LIM_B;i++){if(!bu[i].on){
    bu[i].x=x;bu[i].y=y;bu[i].vy=vy;bu[i].c=c;bu[i].on=1;return;}}}
static void b_upd(float dt){int i;for(i=0;i<LIM_B;i++){if(!bu[i].on)continue;bu[i].y+=bu[i].vy*dt;if(bu[i].y<-10)bu[i].on=0;}}
static void b_draw(void){int i;for(i=0;i<LIM_B;i++){if(!bu[i].on)continue;DR((int)bu[i].x-1,(int)bu[i].y-4,3,8,bu[i].c);}}

/* ========== ENEMY BULLETS ========== */
static void eb_clr(void){memset(eb,0,sizeof(eb));}
static int eb_count(void){int c=0,i;for(i=0;i<LIM_EB;i++)if(eb[i].on)c++;return c;}
static void eb_fire(float x,float y,float vx,float vy,unsigned int c){if(eb_count()>=LIM_EB-2)return;
    int i;for(i=0;i<LIM_EB;i++){if(!eb[i].on){eb[i].x=x;eb[i].y=y;eb[i].vx=vx;eb[i].vy=vy;eb[i].c=c;eb[i].on=1;return;}}}
static void eb_upd(float dt){int i;for(i=0;i<LIM_EB;i++){if(!eb[i].on)continue;
    eb[i].x+=eb[i].vx*dt;eb[i].y+=eb[i].vy*dt;if(eb[i].y>SH+10||eb[i].y<-10||eb[i].x<-10||eb[i].x>SW+10)eb[i].on=0;}}
static void eb_draw(void){int i;for(i=0;i<LIM_EB;i++){if(!eb[i].on)continue;DR((int)eb[i].x-2,(int)eb[i].y-2,4,4,eb[i].c);}}

/* ========== POWERUPS ========== */
static void pw_clr(void){memset(pw,0,sizeof(pw));}
static void pw_sp(float x,float y,PwType t){int i;for(i=0;i<LIM_PW;i++){if(!pw[i].on){
    pw[i].x=x;pw[i].y=y;pw[i].vy=35;pw[i].tp=t;pw[i].on=1;pw[i].an=0;return;}}}
static void pw_upd(float dt){int i;for(i=0;i<LIM_PW;i++){if(!pw[i].on)continue;pw[i].y+=pw[i].vy*dt;pw[i].an+=dt;if(pw[i].y>SH+20)pw[i].on=0;}}
static void pw_draw(void){int i;for(i=0;i<LIM_PW;i++){if(!pw[i].on)continue;unsigned int c;char l;
    switch(pw[i].tp){case PW_SH:c=RGBA(100,200,255,255);l='S';break;case PW_RP:c=RGBA(255,255,100,255);l='R';break;
        case PW_SP:c=RGBA(255,150,50,255);l='W';break;default:c=RGBA(255,80,80,255);l='B';}
    WP(pw[i].x,pw[i].y,7,6,pw[i].an*2,c,CA(c,0.2f));char b[2]={l,0};TS(b,(int)pw[i].x-2,(int)pw[i].y-3,1,RGBA(255,255,255,255));}}

/* ========== BOSS PATTERNS ========== */
static int boss_bullet_count(int base){const DiffConfig*dc=&DIFF_CONFIGS[G.diff];int c=(int)(base*dc->boss_bullet_mult);if(c<2)c=2;return c;}
static void boss_pattern_circle(float cx,float cy,int bc,float speed,float ao){int i;for(i=0;i<bc;i++){
    float angle=ao+(float)i/(float)bc*PI2;eb_fire(cx,cy,cosf(angle)*speed,sinf(angle)*speed,RGBA(255,60,60,255));}}
static void boss_pattern_spiral(float cx,float cy,int arms,float speed,float ao){int i;for(i=0;i<arms;i++){
    float angle=ao+(float)i/(float)arms*PI2;eb_fire(cx,cy,cosf(angle)*speed,sinf(angle)*speed,RGBA(255,100,100,255));}}
static void boss_pattern_aimed(float cx,float cy,float px,float py,int count,float speed){
    float dx=px-cx,dy=py-cy,ba=atan2f(dy,dx),spread=0.5f;int i;for(i=0;i<count;i++){
    float off=(float)(i-count/2)/(float)count*spread;eb_fire(cx,cy,cosf(ba+off)*speed,sinf(ba+off)*speed,RGBA(255,150,50,255));}}

/* ========== OBSTACLES ========== */
static void o_clr(void){memset(ob,0,sizeof(ob));}
static void o_sp(void){int i;for(i=0;i<LIM_O;i++){if(ob[i].on)continue;ob[i].on=1;ob[i].x=rr(40,SW-40);ob[i].y=-40;
    ob[i].vx=rr(-20,20);ob[i].vy=G.spd+rr(0,30);ob[i].r=rf()*PI2;ob[i].rs=rr(-3,3);ob[i].sz=rr(11,26);
    int r=rand()%3;ob[i].si=r==0?4:(r==1?6:3);ob[i].c=tc_col();return;}}
static void o_upd(float dt){int i;for(i=0;i<LIM_O;i++){if(!ob[i].on)continue;ob[i].x+=ob[i].vx*dt;ob[i].y+=ob[i].vy*dt;
    ob[i].r+=ob[i].rs*dt;if(ob[i].y>SH+45){ob[i].on=0;G.scr+=5;}}}
static void o_draw(void){int i;for(i=0;i<LIM_O;i++){if(!ob[i].on)continue;WP(ob[i].x,ob[i].y,ob[i].sz,ob[i].si,ob[i].r,ob[i].c,CA(ob[i].c,0.2f));}}

/* ========== ENEMIES ========== */
static void en_clr(void){memset(em,0,sizeof(em));}

static void en_sp(EType tp,float x,float y,int lv){
    const DiffConfig*dc=&DIFF_CONFIGS[G.diff];int i;
    for(i=0;i<LIM_E;i++){if(em[i].on)continue;memset(&em[i],0,sizeof(Emy));
        em[i].on=1;em[i].tp=tp;em[i].x=x;em[i].y=y;em[i].at=rf()*PI2;
        float lm=1+lv*0.07f,spdm=dc->enemy_speed_mult;
        switch(tp){
            case ET_BAS:em[i].vy=(50+G.dif*7)*spdm;em[i].hp=em[i].mhp=1*lm;em[i].sz=12;em[i].si=3;em[i].c=RGBA(255,100,100,255);break;
            case ET_SHT:em[i].vy=(30+G.dif*4)*spdm;em[i].hp=em[i].mhp=2*lm;em[i].sz=14;em[i].si=4;em[i].c=RGBA(255,180,50,255);
                em[i].srt=mc((1.3f-G.dif*0.04f)/dc->enemy_speed_mult,0.4f,2.5f);em[i].scd=em[i].srt;break;
            case ET_ZIG:em[i].vy=(40+G.dif*5)*spdm;em[i].vx=(65+G.dif*4)*spdm;em[i].hp=em[i].mhp=1*lm;em[i].sz=10;em[i].si=3;em[i].c=RGBA(100,255,100,255);break;
            case ET_FST:em[i].vy=(110+G.dif*8)*spdm;em[i].hp=em[i].mhp=1;em[i].sz=8;em[i].si=3;em[i].c=RGBA(255,255,100,255);break;
            case ET_TNK:em[i].vy=(22+G.dif*2)*spdm;em[i].hp=em[i].mhp=5*lm;em[i].sz=18;em[i].si=6;em[i].c=RGBA(200,100,255,255);
                em[i].srt=0.85f/dc->enemy_speed_mult;em[i].scd=0.85f;break;
            case ET_BOS:em[i].x=SW/2;em[i].y=-65;em[i].vy=16;
                if(lv>=100){em[i].hp=em[i].mhp=200;em[i].sz=50;}else{em[i].hp=em[i].mhp=40+lv*5;em[i].sz=35+lv/10;}
                em[i].si=8;em[i].c=RGBA(255,50,50,255);em[i].srt=mc((0.45f-lv*0.003f)/dc->boss_bullet_mult,0.15f,0.8f);em[i].scd=1;em[i].bph=0;break;
            case ET_FINAL:em[i].x=SW/2;em[i].y=-80;em[i].vy=12;em[i].hp=em[i].mhp=300;em[i].sz=60;
                em[i].si=16;em[i].c=RGBA(255,50,50,255);em[i].srt=0.4f;em[i].scd=1;em[i].bph=0;break;
        }return;
    }
}

static void en_upd(float dt){
    const DiffConfig*dc=&DIFF_CONFIGS[G.diff];int i;
    for(i=0;i<LIM_E;i++){if(!em[i].on)continue;em[i].at+=dt;
        if(em[i].tp==ET_FINAL){em[i].btm+=dt;em[i].pattern_angle+=dt*2.0f;
            if(em[i].bph==0){em[i].y+=20*dt;if(em[i].y>=70){em[i].y=70;em[i].bph=1;em[i].btm=0;}}
            else{em[i].x=SW/2+sinf(em[i].btm*0.8f)*150;em[i].x=mc(em[i].x,70,SW-70);em[i].scd-=dt;
                if(em[i].scd<=0){float hp_pct=em[i].hp/em[i].mhp;
                    if(hp_pct>0.6f){boss_pattern_circle(em[i].x,em[i].y+em[i].sz,12,100,em[i].pattern_angle);}
                    else if(hp_pct>0.3f){boss_pattern_spiral(em[i].x,em[i].y,8,90,em[i].pattern_angle);boss_pattern_aimed(em[i].x,em[i].y,G.px,G.py,5,120);}
                    else{boss_pattern_circle(em[i].x,em[i].y,16,80,em[i].pattern_angle);boss_pattern_circle(em[i].x,em[i].y,16,80,-em[i].pattern_angle);}
                    em[i].scd=em[i].srt*(0.5f+hp_pct*0.5f);}}}
        else if(em[i].tp==ET_BOS){em[i].btm+=dt;em[i].pattern_angle+=dt*1.5f;
            if(em[i].bph==0){em[i].y+=32*dt;if(em[i].y>=52){em[i].y=52;em[i].bph=1;em[i].btm=0;}}
            else if(em[i].bph==1){em[i].x+=sinf(em[i].btm*1.2f)*95*dt;em[i].x=mc(em[i].x,50,SW-50);em[i].scd-=dt;
                if(em[i].scd<=0){boss_pattern_circle(em[i].x,em[i].y+em[i].sz,boss_bullet_count(8),90,em[i].pattern_angle);em[i].scd=em[i].srt;}
                if(em[i].hp<em[i].mhp*0.6f){em[i].bph=2;em[i].srt*=0.85f;}}
            else if(em[i].bph==2){em[i].x+=sinf(em[i].btm*1.8f)*130*dt;em[i].x=mc(em[i].x,50,SW-50);em[i].scd-=dt;
                if(em[i].scd<=0){boss_pattern_spiral(em[i].x,em[i].y,boss_bullet_count(5),85,em[i].pattern_angle);
                    if((int)(em[i].btm*2)%3==0)boss_pattern_aimed(em[i].x,em[i].y,G.px,G.py,3,110);em[i].scd=em[i].srt;}
                if(em[i].hp<em[i].mhp*0.25f){em[i].bph=3;em[i].srt*=0.9f;}}
            else{em[i].x+=sinf(em[i].btm*2.5f)*160*dt;em[i].y=52+sinf(em[i].btm*1.4f)*18;em[i].x=mc(em[i].x,50,SW-50);
                em[i].scd-=dt;if(em[i].scd<=0){boss_pattern_circle(em[i].x,em[i].y,boss_bullet_count(10),80,em[i].pattern_angle);em[i].scd=em[i].srt;}}}
        else{em[i].y+=em[i].vy*dt;if(em[i].tp==ET_ZIG){em[i].x+=em[i].vx*dt;if(em[i].x<35||em[i].x>SW-35)em[i].vx=-em[i].vx;}
            if(em[i].srt>0){em[i].scd-=dt;if(em[i].scd<=0){float dx=G.px-em[i].x,dy=G.py-em[i].y,d=sqrtf(dx*dx+dy*dy);
                if(d>1)eb_fire(em[i].x,em[i].y+em[i].sz,dx/d*(105+G.dif*7)*dc->enemy_speed_mult,dy/d*(105+G.dif*7)*dc->enemy_speed_mult,RGBA(255,150,50,255));em[i].scd=em[i].srt;}}
            if(em[i].y>SH+40)em[i].on=0;}
    }
}

static void en_draw(void){int i;for(i=0;i<LIM_E;i++){if(!em[i].on)continue;unsigned int c=em[i].c;float r=em[i].at*2;
    if(em[i].tp==ET_FINAL||em[i].tp==ET_BOS){float hp_pct=em[i].hp/em[i].mhp;
        bD();DC(em[i].x,em[i].y,em[i].sz+15,CA(c,0.2f+sinf(em[i].at*5)*0.1f),RGBA(0,0,0,0),12);bA();
        WP(em[i].x,em[i].y,em[i].sz,em[i].si,r*0.5f,c,CA(c,0.2f));WP(em[i].x,em[i].y,em[i].sz*0.7f,6,r,CA(c,0.8f),CA(c,0.15f));
        DC(em[i].x,em[i].y,em[i].sz*0.2f*(0.8f+sinf(em[i].at*8)*0.2f),RGBA(255,255,255,200),CA(RGBA(255,0,0,255),0.5f),8);
        unsigned int hc=hp_pct>0.5f?RGBA(0,255,100,255):hp_pct>0.25f?RGBA(255,200,0,255):RGBA(255,50,50,255);
        HB(SW/2-100,7,200,8,hp_pct,hc);const char*bn=em[i].tp==ET_FINAL?"THE ADMIN":"BOSS";TC2(bn,1,1,RGBA(255,100,100,255));}
    else{WP(em[i].x,em[i].y,em[i].sz,em[i].si,r,c,CA(c,0.15f));if(em[i].mhp>2){float pct=em[i].hp/em[i].mhp;HB((int)em[i].x-9,(int)em[i].y-(int)em[i].sz-6,18,3,pct,c);}}
}}

/* ========== LEVEL DATA ========== */
static LD get_lv(int lv){
    LD L;const DiffConfig*dc=&DIFF_CONFIGS[G.diff];
    L.boss=(lv>0&&lv%10==0)?1:0;L.ecnt=5+(int)(lv*0.7f);if(L.boss)L.ecnt=(int)(L.ecnt*0.55f);if(L.ecnt>35)L.ecnt=35;
    L.srt=mc((1.4f-lv*0.01f)*dc->spawn_rate_mult,0.22f,2.0f);
    L.pb=(int)mc(75-lv*1.1f,5,75);L.ps=(int)mc(lv*0.7f,0,28);L.pz=(int)mc(lv*0.45f,0,22);
    L.pf=(int)mc((lv-18)*0.35f,0,18);L.pt=(int)mc((lv-8)*0.28f,0,18);
    int tot=L.pb+L.ps+L.pz+L.pf+L.pt;if(tot<=0){L.pb=50;L.ps=50;tot=100;}
    L.pb=L.pb*100/tot;L.ps=L.ps*100/tot;L.pz=L.pz*100/tot;L.pf=L.pf*100/tot;L.pt=100-L.pb-L.ps-L.pz-L.pf;
    return L;
}
static EType pick_et(LD*L){int r=rand()%100;if(r<L->pb)return ET_BAS;r-=L->pb;if(r<L->ps)return ET_SHT;r-=L->ps;
    if(r<L->pz)return ET_ZIG;r-=L->pz;if(r<L->pf)return ET_FST;return ET_TNK;}

/* ========== SHIPS ========== */
static void draw_ship_type(ShipType type,float x,float y,unsigned int c,float scale){
    float s=11*scale;
    DT3((short)x,(short)(y-s*1.5f),RGBA(255,255,255,220),(short)(x-s),(short)(y+s),c,(short)(x+s),(short)(y+s),c);
    bD();float p=0.6f+sinf(G.t*13)*0.4f;DC(x,y+s+3,5*p*scale,RGBA(255,170,70,(int)(170*p)),RGBA(255,90,0,0),5);bA();
}
static void draw_ship(float x,float y,unsigned int c){
    draw_ship_type(G.ship_type,x,y,c,1.0f);
    if(G.shi&&G.shit>0){bD();float sp=0.4f+sinf(G.t*5)*0.2f;DC(x,y,26,CA(RGBA(100,200,255,255),sp*0.1f),RGBA(0,0,0,0),10);bA();
        WP(x,y,22,8,G.t*2.2f,RGBA(100,200,255,(int)(70*sp)),CA(RGBA(100,200,255,255),0.1f));}
    if(cheat.god_mode){bD();float gp=0.3f+sinf(G.t*8)*0.2f;DC(x,y,30,CA(RGBA(255,215,0,255),gp*0.15f),RGBA(0,0,0,0),12);bA();}
}

/* ========== BACKGROUNDS ========== */
static void bg_grid(float off,unsigned int c){float hz=68,bot=SH+12;int i;
    for(i=-5;i<=5;i++){float bx=SW/2+i*65,tx=SW/2+i*7,a=1-mabs((float)i)/5*0.5f;DL(tx,hz,bx,bot,CA(c,a*0.18f),1);}
    float frac=fmodf(off,1);for(i=0;i<6;i++){float t=((float)i+frac)/6.0f;t=t*t;float y=hz+t*(bot-hz),sp=t*1.1f;DL(SW/2-5*65*sp,y,SW/2+5*65*sp,y,CA(c,t*0.2f),1);}
    DR(0,(int)hz-1,SW,2,CA(c,0.1f));}
static void bg_tunnel(float t,unsigned int c){DL(20,0,20,SH,CA(c,0.3f),1);DL(SW-20,0,SW-20,SH,CA(c,0.3f),1);
    float sp=26,off=fmodf(t*42,sp);int i;for(i=0;i<9;i++){int y=(int)(off+i*sp);if(y>=0&&y<SH)DL(20,y,SW-20,y,CA(c,0.06f),1);}}

/* ========== SAVE SYSTEM ========== */
static void save_init_default(void){memset(&save_data,0,sizeof(SaveData));save_data.magic=SAVE_MAGIC;
    save_data.ships_unlocked=1;save_data.is_first_time=1;save_data.language=LANG_EN;}
static int save_load(void){SceUID fd=sceIoOpen(SAVE_PATH,PSP_O_RDONLY,0777);if(fd<0){save_init_default();return 0;}
    int bytes=sceIoRead(fd,&save_data,sizeof(SaveData));sceIoClose(fd);
    if(bytes!=sizeof(SaveData)||save_data.magic!=SAVE_MAGIC){save_init_default();return 0;}
    if(save_data.language>=LANG_COUNT)save_data.language=LANG_EN;
    complete_badge.unlocked=save_data.game_completed;int i;for(i=0;i<ACHIEVEMENT_COUNT;i++)
        achievements[i].unlocked=(save_data.achievements_unlocked&(1<<i))?1:0;return 1;}
static int save_write(void){sceIoMkdir("ms0:/PSP/GAME/CyberVelocity",0777);
    SceUID fd=sceIoOpen(SAVE_PATH,PSP_O_WRONLY|PSP_O_CREAT|PSP_O_TRUNC,0777);if(fd<0)return 0;
    save_data.magic=SAVE_MAGIC;int bytes=sceIoWrite(fd,&save_data,sizeof(SaveData));sceIoClose(fd);return(bytes==sizeof(SaveData));}
static void save_add_score(int score){int i,j;for(i=0;i<LEADERBOARD_SIZE;i++){if(score>save_data.high_scores[i]){
    for(j=LEADERBOARD_SIZE-1;j>i;j--)save_data.high_scores[j]=save_data.high_scores[j-1];save_data.high_scores[i]=score;save_write();return;}}}
static void save_update_level(int level){if(level>save_data.max_level_reached){save_data.max_level_reached=level;if(level>=50)save_data.ships_unlocked=0x1F;save_write();}}
static int ship_is_unlocked(int ship_index){if(cheat.all_ships_unlocked)return 1;return(save_data.ships_unlocked&(1<<ship_index))!=0;}

/* ========== ACHIEVEMENTS ========== */
static void achievement_unlock(AchievementID id){if(id<0||id>=ACHIEVEMENT_COUNT||achievements[id].unlocked)return;
    achievements[id].unlocked=1;save_data.achievements_unlocked|=(1<<id);ach_notify.active=1;ach_notify.achievement_id=id;
    ach_notify.timer=0;ach_notify.slide_x=SW+200;ach_notify.target_x=SW-170;snd_play_prio(SFX_LEVELUP,1.0f,SFX_PRIO_HIGH);save_write();}
static void achievement_notify_update(float dt){if(!ach_notify.active)return;ach_notify.timer+=dt;
    if(ach_notify.timer<0.5f)ach_notify.slide_x=lerp_ease_out(SW+200,ach_notify.target_x,ach_notify.timer/0.5f);
    else if(ach_notify.timer<3.0f)ach_notify.slide_x=ach_notify.target_x;
    else if(ach_notify.timer<3.5f)ach_notify.slide_x=lerp_ease_out(ach_notify.target_x,SW+200,(ach_notify.timer-3.0f)/0.5f);
    else ach_notify.active=0;}

/* TASK 3: Draw notification panel - handles both achievement and progress record cards */
static void achievement_notify_draw(void){
    if(!ach_notify.active) return;
    int x=(int)ach_notify.slide_x,y=8,w=160,h=45;
    DR(x,y,w,h,RGBA(10,10,20,230));
    DL(x,y,x+w,y,RGBA(255,215,0,255),2);
    DL(x,y+h,x+w,y+h,RGBA(255,215,0,255),2);
    if(ach_notify.achievement_id==-2){
        /* Progress record notification */
        int pct=(int)ach_notify.display_time;
        char pstr[20]="PROGRESS: "; char pn[5]; i2s(pct,pn); strcat(pstr,pn); strcat(pstr,"%");
        TS("NEW RECORD", x+10,y+8, 1,RGBA(100,255,180,255));
        TS(pstr,        x+10,y+20,1,RGBA(255,255,255,255));
        TS("CAMPAIGN",  x+10,y+32,1,RGBA(180,180,180,255));
    } else if(ach_notify.achievement_id>=0){
        Achievement*ach=&achievements[ach_notify.achievement_id];
        TS("ACHIEVEMENT",x+10,y+8, 1,RGBA(255,215,0,255));
        TS(ach->name,    x+10,y+20,1,RGBA(255,255,255,255));
        TS(ach->desc,    x+10,y+32,1,RGBA(180,180,180,255));
    }
}

/* TASK 3: Trigger the sliding progress notification */
static void progress_notify_trigger(int pct){
    ach_notify.active=1;
    ach_notify.achievement_id=-2;
    ach_notify.timer=0;
    ach_notify.slide_x=(float)(SW+200);
    ach_notify.target_x=(float)(SW-170);
    ach_notify.display_time=(float)pct;
    snd_play_prio(SFX_LEVELUP,1.0f,SFX_PRIO_HIGH);
}

/* Forward declarations needed by cheat_process_input */
static void warp_start(int next_level);
static void warp_start_post_boss(int next_level,int defeated_level);

/* ========== CHEATS ========== */
static void cheat_init(void){memset(&cheat,0,sizeof(CheatState));cheat.notify_color=RGBA(255,215,0,255);}
static void cheat_reset_all(void){cheat.god_mode=0;memset(cheat.buffer,0,sizeof(cheat.buffer));cheat.index=0;}
static void cheat_add_input(unsigned int button){int i;for(i=0;i<CHEAT_BUFFER_SIZE-1;i++)cheat.buffer[i]=cheat.buffer[i+1];cheat.buffer[CHEAT_BUFFER_SIZE-1]=button;}
static int cheat_check_sequence(const unsigned int*seq,int len){if(len>CHEAT_BUFFER_SIZE)return 0;int i,start=CHEAT_BUFFER_SIZE-len;for(i=0;i<len;i++)if(cheat.buffer[start+i]!=seq[i])return 0;return 1;}
static void cheat_notify(const char*msg,int on){strncpy(cheat.notify_msg,msg,47);cheat.notify_msg[47]=0;cheat.notify_timer=2.5f;cheat.notify_color=on?RGBA(0,255,100,255):RGBA(255,80,80,255);snd_play_prio(SFX_POWERUP,1.0f,SFX_PRIO_HIGH);}
static void cheat_update(float dt){if(cheat.notify_timer>0)cheat.notify_timer-=dt;}

/* TASK 1: cheat_process_input - added SELECT to scan list + SKIP_BOSS sequence */
static void cheat_process_input(void){
    unsigned int btns[]={PSP_CTRL_UP,PSP_CTRL_DOWN,PSP_CTRL_LEFT,PSP_CTRL_RIGHT,
                         PSP_CTRL_LTRIGGER,PSP_CTRL_RTRIGGER,PSP_CTRL_SELECT};
    int i;
    for(i=0;i<7;i++){
        if((gp.Buttons&btns[i])&&!(gpo.Buttons&btns[i])){
            cheat_add_input(btns[i]);
            if(cheat_check_sequence(CHEAT_GOD_MODE,CHEAT_GOD_MODE_LEN)){
                cheat.god_mode=!cheat.god_mode;
                cheat_notify(cheat.god_mode?"GOD MODE ON":"GOD MODE OFF",cheat.god_mode);
                memset(cheat.buffer,0,sizeof(cheat.buffer));
            }
            if(cheat_check_sequence(CHEAT_UNLOCK_ALL,CHEAT_UNLOCK_ALL_LEN)){
                cheat.all_ships_unlocked=!cheat.all_ships_unlocked;
                cheat_notify(cheat.all_ships_unlocked?"ALL SHIPS":"SHIPS LOCKED",cheat.all_ships_unlocked);
                memset(cheat.buffer,0,sizeof(cheat.buffer));
            }
            /* TASK 1: Skip to Level 100 boss: UP RIGHT DOWN LEFT SELECT */
            if(cheat_check_sequence(CHEAT_SKIP_BOSS,CHEAT_SKIP_BOSS_LEN)){
                G.lv=99; G.lvc=1;
                cheat_notify("WARP TO LV 100",1);
                memset(cheat.buffer,0,sizeof(cheat.buffer));
                G.sc=SC_WARP;
                warp_start_post_boss(100,90);
            }
        }
    }
}
static void cheat_draw_notification(void){if(cheat.notify_timer>0){float a=mc(cheat.notify_timer,0,1);TGC(cheat.notify_msg,SH/2+35,2,CA(cheat.notify_color,a),CA(cheat.notify_color,a*0.3f));}}

/* ========== GIFT BOX ========== */
static void gift_box_init(void){gift_box.visible=save_data.game_completed;gift_box.selected=0;gift_box.panel_open=0;}
static void gift_box_update(float dt){if(!gift_box.visible)return;gift_box.bounce_timer+=dt;gift_box.arrow_y=sinf(gift_box.bounce_timer*4)*5;
    if(gift_box.panel_open){gift_box.panel_alpha+=dt*4;if(gift_box.panel_alpha>1)gift_box.panel_alpha=1;}else{gift_box.panel_alpha-=dt*4;if(gift_box.panel_alpha<0)gift_box.panel_alpha=0;}}
static void gift_box_draw(void){if(!gift_box.visible)return;int bx=SW-45,by=SH-45;DR(bx,by,35,30,RGBA(255,100,100,255));
    DR(bx-3,by+10,41,5,RGBA(255,200,50,255));DR(bx+15,by,5,30,RGBA(255,200,50,255));DC(bx+17,by-3,6,RGBA(255,200,50,255),RGBA(200,150,30,255),6);
    int ay=by-20+(int)gift_box.arrow_y;DT(bx+17,ay+10,bx+10,ay,bx+24,ay,RGBA(255,255,255,200));TS(L(STR_GIFT),bx-5,by+35,1,RGBA(255,200,50,200));
    if(gift_box.panel_alpha>0.01f){int px=SW/2-110,py=SH/2-70,pw=220,ph=140;DR(px,py,pw,ph,RGBA(10,10,20,(int)(gift_box.panel_alpha*240)));
        TS("CHEAT CODES",px+60,py+10,2,CA(RGBA(255,215,0,255),gift_box.panel_alpha));
        TS("GOD MODE: UP UP DOWN DOWN L R",px+10,py+40,1,CA(RGBA(255,255,255,255),gift_box.panel_alpha));
        TS("UNLOCK: L R L R L-TRIG R-TRIG",px+10,py+60,1,CA(RGBA(255,255,255,255),gift_box.panel_alpha));
        TS("CIRCLE TO CLOSE",px+50,py+ph-15,1,CA(tc_col(),gift_box.panel_alpha*0.5f));}}
static void complete_badge_update(float dt){if(!complete_badge.unlocked)return;complete_badge.glow_timer+=dt;complete_badge.alpha=0.6f+sinf(complete_badge.glow_timer*2.5f)*0.4f;}
static void complete_badge_draw(int y){if(!complete_badge.unlocked)return;TGC("100% COMPLETE",y,2,RGBA(255,215,0,(int)(complete_badge.alpha*255)),RGBA(255,200,50,(int)(complete_badge.alpha*80)));}

/* ========== GAME INIT ========== */
static void g_init(void){const DiffConfig*dc=&DIFF_CONFIGS[G.diff];G.px=SW/2;G.py=SH-52;G.ptx=G.px;G.pty=G.py;G.spd=85;G.dst=0;G.scr=0;G.alv=1;
    G.shk=0;G.shx=G.shy=0;G.scd=0;G.dif=1;G.gt=0;G.fcd=0;G.frt=0.13f;G.shi=0;G.shit=0;G.rap=0;G.rapt=0;G.spr2=0;G.sprt=0;
    G.bmb=dc->player_bombs;G.cmb=0;G.mcmb=0;G.cmbt=0;G.slw=0;G.lv=1;G.esp=0;G.ekl=0;G.etot=0;G.lvc=0;G.lct=0;G.ba=0;
    G.fla=0;G.ppt=0;G.death_timer=0;G.death_snd_played=0;G.ship_anim=0;G.boss_spawned_this_level=0;G.final_boss_defeated=0;G.no_damage_this_level=1;G.bomb_kills=0;
    /* TASK 3: reset session tracking on each new game */
    G.session_max_level=0; G.progress_notified=0;
    memset(&G.warp,0,sizeof(WarpState));cheat_reset_all();p_clr();o_clr();t_clr();s_clr();b_clr();en_clr();eb_clr();pw_clr();e_clr();}

/* TASK 3: track session_max_level in start_lv */
static void start_lv(int lv){G.lv=lv;LD L=get_lv(lv);G.etot=L.ecnt;G.esp=0;G.ekl=0;G.lvc=0;G.ba=0;G.scd=0.7f;G.boss_spawned_this_level=0;G.no_damage_this_level=1;
    if(lv>G.max_level_ever)G.max_level_ever=lv;
    if(lv>G.session_max_level)G.session_max_level=lv;
    save_update_level(lv);en_clr();eb_clr();o_clr();}

static void use_bomb(void){if(G.bmb<=0)return;G.bmb--;G.fla=1;G.flc=RGBA(255,255,255,255);G.shk=5;snd_play_prio(SFX_BOMB,1.0f,SFX_PRIO_HIGH);int kills=0,i;
    for(i=0;i<LIM_E;i++){if(!em[i].on)continue;if(em[i].tp==ET_BOS||em[i].tp==ET_FINAL){em[i].hp-=12;if(em[i].hp<=0){em[i].on=0;G.ekl++;G.scr+=500;kills++;}}
        else{e_sp(em[i].x,em[i].y,em[i].sz+6,em[i].c);em[i].on=0;G.ekl++;G.scr+=15;kills++;}}
    for(i=0;i<LIM_EB;i++)eb[i].on=0;for(i=0;i<LIM_O;i++){if(ob[i].on){e_sp(ob[i].x,ob[i].y,12,ob[i].c);ob[i].on=0;G.scr+=3;}}G.bomb_kills+=kills;}

/* ========== DIALOGUE ========== */
static void dialogue_init(void){g_dialogue.active=1;g_dialogue.line_index=0;g_dialogue.waiting_input=0;g_dialogue.input_cooldown=15;
    if(FINAL_DIALOGUE_COUNT>0)tw_init(&g_dialogue.tw,FINAL_DIALOGUE[0].text,0.025f);}
static void dialogue_advance(void){g_dialogue.line_index++;g_dialogue.input_cooldown=10;
    if(g_dialogue.line_index>=FINAL_DIALOGUE_COUNT){g_dialogue.active=0;return;}tw_init(&g_dialogue.tw,FINAL_DIALOGUE[g_dialogue.line_index].text,0.025f);g_dialogue.waiting_input=0;}

/* ========== CINEMATIC ========== */
static void cinematic_init(void){memset(&g_cinematic,0,sizeof(CinematicState));g_cinematic.active=1;g_cinematic.phase=CIN_SHIP_CENTER_LERP;
    g_cinematic.ship_start_x=G.px;g_cinematic.ship_start_y=G.py;g_cinematic.ship_x=G.px;g_cinematic.ship_y=G.py;
    g_cinematic.ship_target_x=SW/2;g_cinematic.ship_target_y=SH/2;g_cinematic.lerp_duration=1.5f;g_cinematic.warp_speed_mult=1.0f;
    achievement_unlock(ACH_GAME_COMPLETE);save_data.game_completed=1;complete_badge.unlocked=1;save_write();}

static void dialogue_init_with_boss_delay(void){en_sp(ET_FINAL,SW/2,-80,100);G.boss_spawned_this_level=1;G.ba=1;
    memset(&g_cinematic,0,sizeof(CinematicState));g_cinematic.active=1;g_cinematic.phase=CIN_BOSS_SPAWN_DELAY;snd_play_prio(SFX_BOSS,1.0f,SFX_PRIO_HIGH);}

static void warp_start(int next_level){G.warp.active=1;G.warp.timer=0;G.warp.duration=2.5f;G.warp.star_speed_mult=1.0f;G.warp.phase=0;G.warp.next_level=next_level;
    G.warp.is_post_boss=0;en_clr();eb_clr();o_clr();pw_clr();b_clr();}
static void warp_start_post_boss(int next_level,int defeated_level){G.warp.active=1;G.warp.timer=0;G.warp.duration=WPB_P3_END;G.warp.star_speed_mult=1.0f;G.warp.phase=0;
    G.warp.next_level=next_level;G.warp.is_post_boss=1;G.warp.message_duration=3.0f;G.warp.message_index=boss_message_index;boss_message_index=(boss_message_index+1)%NUM_BOSS_MESSAGES;
    int qi=defeated_level/10;if(qi>=1&&qi<=9){G.warp.show_quote=1;G.warp.quote_text=BOSS_QUOTES[qi];tw_init(&G.warp.tw,G.warp.quote_text,0.04f);}else G.warp.show_quote=0;
    en_clr();eb_clr();o_clr();pw_clr();b_clr();}

/*
 * TASK 2: warp_update
 * Post-boss warp timeline (is_post_boss == 1):
 *   Phase 0  [0.0 - 1.5s]  Ship lerps to center, starfield accelerates to 12x
 *   Phase 1  [1.5 - 4.5s]  Hold warp speed; typewriter quote fades in/holds/out
 *   Phase 2  [4.5 - 6.5s]  Hold warp speed; "LEVEL N" fades in/holds/out
 *   Phase 3  [6.5 - 8.0s]  Starfield decelerates; ship lerps back to SH-52
 *   Phase 4  [8.0s+]        start_lv(), transition to SC_GAME
 */
static void warp_update(float dt){
    if(!G.warp.active)return;
    G.warp.timer+=dt;
    float t=G.warp.timer;

    if(G.warp.is_post_boss){
        /* ---- Phase 0: ship lerps to center, stars accelerate ---- */
        if(t<=WPB_P0_END){
            float p=t/WPB_P0_END;
            float ep=p*p*(3.0f-2.0f*p);               /* smooth-step */
            G.warp.star_speed_mult=1.0f+ep*11.0f;     /* 1x -> 12x  */
            G.px=lerp_smooth(G.px,(float)(SW/2),dt*4);
            G.py=lerp_smooth(G.py,(float)(SH/2),dt*4);
            G.warp.message_alpha=0;
        }
        /* ---- Phase 1: typewriter quote ---- */
        else if(t<=WPB_P1_END){
            G.warp.star_speed_mult=12.0f;
            float pt=t-WPB_P0_END;
            float pd=WPB_P1_END-WPB_P0_END;  /* 3.0s */
            if(pt<0.5f)         G.warp.message_alpha=pt/0.5f;
            else if(pt<pd-0.5f) G.warp.message_alpha=1.0f;
            else                G.warp.message_alpha=(pd-pt)/0.5f;
            G.warp.message_alpha=mc(G.warp.message_alpha,0,1);
            if(G.warp.show_quote) tw_update(&G.warp.tw,dt);
        }
        /* ---- Phase 2: "LEVEL N" display ---- */
        else if(t<=WPB_P2_END){
            G.warp.star_speed_mult=12.0f;
            float pt=t-WPB_P1_END;
            float pd=WPB_P2_END-WPB_P1_END;  /* 2.0s */
            if(pt<0.4f)         G.warp.message_alpha=pt/0.4f;
            else if(pt<pd-0.4f) G.warp.message_alpha=1.0f;
            else                G.warp.message_alpha=(pd-pt)/0.4f;
            G.warp.message_alpha=mc(G.warp.message_alpha,0,1);
        }
        /* ---- Phase 3: decelerate, ship back to gameplay position ---- */
        else if(t<=WPB_P3_END){
            float pt=t-WPB_P2_END;
            float pd=WPB_P3_END-WPB_P2_END;  /* 1.5s */
            float p=pt/pd;
            float ep=p*p*(3.0f-2.0f*p);       /* smooth-step deceleration */
            G.warp.star_speed_mult=12.0f*(1.0f-ep)+1.0f*ep;
            if(G.warp.star_speed_mult<1.0f) G.warp.star_speed_mult=1.0f;
            G.px=lerp_smooth(G.px,(float)(SW/2),dt*3);
            G.py=lerp_ease_in_out(G.py,(float)(SH-52),dt*4*ep+0.01f);
            G.ptx=G.px; G.pty=G.py;
            G.warp.message_alpha=0;
        }
        /* ---- Phase 4: enter game ---- */
        else{
            G.warp.active=0;
            G.warp.star_speed_mult=1.0f;
            G.px=mc(G.px,28.0f,(float)(SW-28));
            G.py=(float)(SH-52);
            G.ptx=G.px; G.pty=G.py;
            start_lv(G.warp.next_level);
            G.sc=SC_GAME;
        }
        st_update_speed(dt,G.warp.star_speed_mult);
        return;
    }

    /* ---- Normal (non-boss) warp ---- */
    float dur=G.warp.duration;
    float p1=dur*0.3f,p2=dur*0.6f;
    if(t<p1){G.warp.star_speed_mult=1+t/p1*t/p1*11;}
    else if(t<p2){G.warp.star_speed_mult=12;G.px=lerp_smooth(G.px,SW/2,dt*3);G.py=lerp_smooth(G.py,SH/2-20,dt*3);}
    else if(t<dur){float pg=(t-p2)/(dur-p2);G.warp.star_speed_mult=12-lerp_ease_out(0,11,pg);if(G.warp.star_speed_mult<1)G.warp.star_speed_mult=1;
        G.px=lerp_smooth(G.px,SW/2,dt*5);G.py=lerp_ease_in_out(G.py,SH-52,dt*4*pg);G.ptx=G.px;G.pty=G.py;}
    else{G.warp.active=0;G.warp.star_speed_mult=1;G.ptx=G.px;G.pty=G.py;start_lv(G.warp.next_level);G.sc=SC_GAME;}
    st_update_speed(dt,G.warp.star_speed_mult);
}

/* TASK 2: warp_draw - cleanly separates post-boss phases for rendering */
static void warp_draw(void){
    DR(0,0,SW,SH,RGBA(1,1,3,255));
    st_draw_warp(G.warp.star_speed_mult);
    bg_tunnel(G.gt+G.warp.timer*20,CA(tc_col(),0.15f));
    draw_ship(G.px,G.py,tc_col());
    p_upd(G.dt); p_draw();

    if(G.warp.is_post_boss){
        float t=G.warp.timer;
        /* Phase 1: show typewriter quote */
        if(t>WPB_P0_END && t<=WPB_P1_END && G.warp.message_alpha>0.01f){
            if(G.warp.show_quote && G.warp.quote_text){
                char buf[64];
                int ch=G.warp.tw.char_index;
                int len=(int)strlen(G.warp.quote_text);
                if(ch>len)ch=len; if(ch>63)ch=63;
                strncpy(buf,G.warp.quote_text,ch); buf[ch]=0;
                TGC(buf,SH/2-10,2,
                    CA(RGBA(255,220,100,255),G.warp.message_alpha),
                    CA(RGBA(255,200,50,255), G.warp.message_alpha*0.3f));
            } else {
                TGC(BOSS_MESSAGES[G.warp.message_index],SH/2-10,2,
                    CA(RGBA(255,220,100,255),G.warp.message_alpha),
                    CA(RGBA(255,200,50,255), G.warp.message_alpha*0.3f));
            }
        }
        /* Phase 2: show level number */
        if(t>WPB_P1_END && t<=WPB_P2_END && G.warp.message_alpha>0.01f){
            char lb[20]="LEVEL "; char ln[4]; i2s(G.warp.next_level,ln); strcat(lb,ln);
            TGC(lb,SH/2-10,3,
                CA(tc_col(),G.warp.message_alpha),
                CA(tc_glw(),G.warp.message_alpha*0.4f));
        }
        return;
    }

    /* Normal warp: show level label with fade in/out */
    float dur=G.warp.duration;
    float t2=G.warp.timer;
    float a=mc(t2<0.5f?t2/0.5f:(t2>dur-0.5f?(dur-t2)/0.5f:1.0f),0,1);
    char lb[20]="LEVEL "; char ln[4]; i2s(G.warp.next_level,ln); strcat(lb,ln);
    TGC(lb,SH/2-10,3,CA(tc_col(),a),CA(tc_glw(),a*0.5f));
    if(G.warp.next_level%10==0){
        float p=0.5f+sinf(G.t*4)*0.5f;
        TGC("WARNING BOSS",SH/2+18,2,RGBA(255,50,50,(int)(p*a*255)),RGBA(255,0,0,(int)(a*25)));
    }
}

/* ========== CINEMATIC UPDATE & DRAW ========== */
static void u_cinematic(float dt){g_cinematic.timer+=dt;g_cinematic.phase_timer+=dt;g_cinematic.frozen_earth_anim+=dt;if(snow_persistent)snow_update(dt);
    switch(g_cinematic.phase){
        case CIN_BOSS_SPAWN_DELAY:en_upd(dt);st_update(dt);{int i;for(i=0;i<LIM_E;i++)if(em[i].on&&em[i].tp==ET_FINAL&&em[i].y>30)g_cinematic.boss_render_frames++;}
            if(g_cinematic.boss_render_frames>=60){g_cinematic.phase=CIN_DIALOGUE;g_cinematic.phase_timer=0;dialogue_init();}break;
        case CIN_DIALOGUE:st_update(dt);en_upd(dt);tw_update(&g_dialogue.tw,dt);
            if(g_dialogue.input_cooldown>0)g_dialogue.input_cooldown--;if(g_dialogue.tw.complete&&!g_dialogue.waiting_input)g_dialogue.waiting_input=1;
            if(BP(PSP_CTRL_CROSS)&&g_dialogue.input_cooldown<=0){if(!g_dialogue.tw.complete)tw_skip(&g_dialogue.tw);else{snd_play(SFX_MENU_SEL);dialogue_advance();}}
            if(!g_dialogue.active){g_cinematic.active=0;G.sc=SC_GAME;}break;
        case CIN_SHIP_CENTER_LERP:g_cinematic.lerp_progress+=dt/g_cinematic.lerp_duration;
            if(g_cinematic.lerp_progress>=1){g_cinematic.ship_x=g_cinematic.ship_target_x;g_cinematic.ship_y=g_cinematic.ship_target_y;g_cinematic.phase=CIN_WARP_OUT;g_cinematic.phase_timer=0;}
            else{g_cinematic.ship_x=lerp_ease_in_out(g_cinematic.ship_start_x,g_cinematic.ship_target_x,g_cinematic.lerp_progress);
                g_cinematic.ship_y=lerp_ease_in_out(g_cinematic.ship_start_y,g_cinematic.ship_target_y,g_cinematic.lerp_progress);}
            g_cinematic.warp_speed_mult=1+g_cinematic.lerp_progress*5;st_update_speed(dt,g_cinematic.warp_speed_mult);break;
        case CIN_WARP_OUT:g_cinematic.warp_speed_mult+=dt*8;if(g_cinematic.warp_speed_mult>20)g_cinematic.warp_speed_mult=20;st_update_speed(dt,g_cinematic.warp_speed_mult);
            if(g_cinematic.phase_timer>2){g_cinematic.phase=CIN_SHIP_FLYUP;g_cinematic.phase_timer=0;}break;
        case CIN_SHIP_FLYUP:g_cinematic.ship_y-=180*dt;st_update_speed(dt,g_cinematic.warp_speed_mult);
            if(g_cinematic.ship_y<-60){g_cinematic.phase=CIN_FADE_BLACK;g_cinematic.phase_timer=0;g_cinematic.fade_alpha=0;}break;
        case CIN_FADE_BLACK:g_cinematic.fade_alpha+=dt*0.7f;if(g_cinematic.fade_alpha<1)st_update_speed(dt,g_cinematic.warp_speed_mult);
            if(g_cinematic.fade_alpha>=1){g_cinematic.fade_alpha=1;g_cinematic.phase=CIN_FROZEN_REVEAL;g_cinematic.phase_timer=0;snow_init();}break;
        case CIN_FROZEN_REVEAL:g_cinematic.fade_alpha=mc(1-g_cinematic.phase_timer*0.4f,0,1);g_cinematic.ship_x=SW/2-60;g_cinematic.ship_y=SH-75;
            if(g_cinematic.phase_timer>3){g_cinematic.phase=CIN_PILOT_EXIT;g_cinematic.phase_timer=0;g_cinematic.pilot_x=g_cinematic.ship_x;g_cinematic.pilot_y=g_cinematic.ship_y;g_cinematic.pilot_visible=1;}break;
        case CIN_PILOT_EXIT:if(g_cinematic.pilot_x<g_cinematic.ship_x+80)g_cinematic.pilot_x+=30*dt;
            if(g_cinematic.phase_timer>3){g_cinematic.phase=CIN_LORE_TEXT;g_cinematic.phase_timer=0;g_cinematic.fade_alpha=0;tw_init(&g_typewriter,FROZEN_LORE,0.045f);}break;
        case CIN_LORE_TEXT:tw_update(&g_typewriter,dt);g_cinematic.fade_alpha=mc(g_cinematic.phase_timer*0.3f,0,0.7f);if(g_typewriter.complete){g_cinematic.phase=CIN_LORE_WAIT_INPUT;g_cinematic.phase_timer=0;}break;
        case CIN_LORE_WAIT_INPUT:if(BP(PSP_CTRL_CROSS)){g_cinematic.phase=CIN_THE_END;g_cinematic.phase_timer=0;snd_play(SFX_MENU_SEL);}break;
        case CIN_THE_END:if(g_cinematic.phase_timer>3.5f){g_cinematic.phase=CIN_CHAPTER2;g_cinematic.phase_timer=0;}break;
        case CIN_CHAPTER2:if(g_cinematic.phase_timer>2){g_cinematic.phase=CIN_WAIT_INPUT;g_cinematic.phase_timer=0;}break;
        case CIN_WAIT_INPUT:if(BP(PSP_CTRL_CROSS)){audio_flush_complete();snow_persistent=0;snow_active=0;save_add_score(G.scr);tr_start(SC_MENU,0,1,RGBA(0,0,0,255));}break;
        default:break;}}

static void d_cinematic(void){unsigned int tc=tc_col();
    switch(g_cinematic.phase){
        case CIN_BOSS_SPAWN_DELAY:DR(0,0,SW,SH,RGBA(1,1,3,255));st_draw();bg_tunnel(G.t,tc_dim());en_draw();draw_ship(G.px,G.py,tc);
            {float p=0.5f+sinf(G.t*6)*0.5f;TGC("WARNING",SH-40,3,RGBA(255,50,50,(int)(p*255)),RGBA(255,0,0,30));}break;
        case CIN_DIALOGUE:DR(0,0,SW,SH,RGBA(1,1,3,255));st_draw();bg_tunnel(G.t,tc_dim());en_draw();draw_ship(G.px,G.py,tc);
            if(g_dialogue.active&&g_dialogue.line_index<FINAL_DIALOGUE_COUNT){const DialogueLine*ln=&FINAL_DIALOGUE[g_dialogue.line_index];
                DR(0,0,SW,70,RGBA(0,0,0,220));DL(0,70,SW,70,ln->is_boss?RGBA(255,50,50,255):tc,2);
                TS(ln->is_boss?"ADMIN":"PILOT",10,5,1,ln->is_boss?RGBA(255,50,50,255):tc);
                char buf[128];int ch=g_dialogue.tw.char_index,len=(int)strlen(ln->text);if(ch>len)ch=len;if(ch>127)ch=127;strncpy(buf,ln->text,ch);buf[ch]=0;
                TS(buf,10,20,1,RGBA(255,255,255,255));if(g_dialogue.waiting_input){float p=0.5f+sinf(G.t*5)*0.5f;TS("X",SW-25,55,2,CA(tc,p));}}break;
        case CIN_SHIP_CENTER_LERP:case CIN_WARP_OUT:case CIN_SHIP_FLYUP:DR(0,0,SW,SH,RGBA(1,1,3,255));st_draw_warp(g_cinematic.warp_speed_mult);
            draw_ship(g_cinematic.ship_x,g_cinematic.ship_y,tc);{float p=g_cinematic.lerp_progress;TGC("ESCAPING THE GRID",SH-40,2,CA(tc,p),CA(tc,p*0.3f));}break;
        case CIN_FADE_BLACK:DR(0,0,SW,SH,RGBA(1,1,3,255));st_draw_warp(g_cinematic.warp_speed_mult);DR(0,0,SW,SH,RGBA(0,0,0,(int)(g_cinematic.fade_alpha*255)));break;
        case CIN_FROZEN_REVEAL:case CIN_PILOT_EXIT:{int i;for(i=0;i<8;i++){float t=(float)i/8;DR(0,i*(SH/8),SW,SH/8,CL(RGBA(5,10,25,255),RGBA(30,50,80,255),t));}}
            {int mx;for(mx=0;mx<6;mx++){int px=mx*100-20,py=100+(mx%3)*25;DT(px+50,py,px,SH-60,px+100,SH-60,RGBA(60,80,120,255));}}
            DR(0,SH-50,SW,50,RGBA(200,220,240,255));snow_draw();draw_ship_type(G.ship_type,g_cinematic.ship_x,g_cinematic.ship_y,tc,1);
            if(g_cinematic.pilot_visible){DR((int)g_cinematic.pilot_x-5,(int)g_cinematic.pilot_y,10,20,RGBA(80,120,180,255));DC(g_cinematic.pilot_x,g_cinematic.pilot_y-8,6,RGBA(255,220,180,255),RGBA(255,200,150,255),8);}
            DC(SW-80,60,35,RGBA(200,220,255,255),RGBA(150,180,230,200),16);{float p=0.6f+sinf(g_cinematic.phase_timer*2)*0.4f;TGC("TRUTH REVEALED",20,2,CA(RGBA(200,220,255,255),p),CA(RGBA(100,150,255,255),p*0.3f));}
            if(g_cinematic.fade_alpha>0)DR(0,0,SW,SH,RGBA(0,0,0,(int)(g_cinematic.fade_alpha*255)));break;
        case CIN_LORE_TEXT:case CIN_LORE_WAIT_INPUT:DR(0,0,SW,SH,RGBA(5,8,15,255));snow_draw();DR(0,0,SW,SH,RGBA(0,0,0,(int)(g_cinematic.fade_alpha*255)));
            {char buf[256];int ch=g_typewriter.char_index,len=(int)strlen(FROZEN_LORE);if(ch>len)ch=len;if(ch>255)ch=255;strncpy(buf,FROZEN_LORE,ch);buf[ch]=0;TGC(buf,SH/2-20,2,RGBA(180,200,230,255),RGBA(100,130,180,80));}
            if(g_cinematic.phase==CIN_LORE_WAIT_INPUT){float p=0.5f+sinf(G.t*4)*0.5f;TC2("PRESS X",SH-25,1,CA(RGBA(255,255,255,255),p));}break;
        case CIN_THE_END:DR(0,0,SW,SH,RGBA(0,0,0,255));snow_draw();{float a;if(g_cinematic.phase_timer<1)a=g_cinematic.phase_timer;else if(g_cinematic.phase_timer<2.5f)a=1;else a=mc(3.5f-g_cinematic.phase_timer,0,1);
            TGC("THE END?",SH/2,4,CA(RGBA(255,255,255,255),a),CA(RGBA(150,180,220,255),a*0.3f));}break;
        case CIN_CHAPTER2:case CIN_WAIT_INPUT:DR(0,0,SW,SH,RGBA(0,0,0,255));snow_draw();{float a=mc(g_cinematic.phase_timer,0,1);
            TGC("CYBER VELOCITY",SH/2-30,4,CA(RGBA(0,255,255,255),a),CA(RGBA(0,150,150,255),a*0.4f));TGC("CHAPTER 2",SH/2+10,3,CA(RGBA(255,200,50,255),a),CA(RGBA(200,150,30,255),a*0.3f));
            TGC("COMING SOON",SH/2+40,2,CA(RGBA(200,200,200,255),a*0.7f),CA(RGBA(100,100,100,255),a*0.2f));
            if(g_cinematic.phase==CIN_WAIT_INPUT){float p=0.5f+sinf(G.t*4)*0.5f;TC2("PRESS X",SH-25,1,CA(RGBA(255,255,255,255),p));}}break;
        default:DR(0,0,SW,SH,RGBA(0,0,0,255));break;}}

/* ========== SCENES ========== */
static void u_sp(float dt){G.spt+=dt;if(G.spp==0){G.srv+=dt*0.7f;if(G.srv>=1){G.srv=1;G.spp=1;G.spr=0;G.spa=1;}}
    else if(G.spp==1){G.spr+=dt*230;G.spa-=dt*1.2f;if(G.spa<=0){G.spa=0;G.spp=2;G.spf=0;}}else{G.spf+=dt*0.5f;if(G.spf>1.4f)tr_start(SC_MENU,0,0.5f,RGBA(0,0,0,255));}
    if(BP(PSP_CTRL_CROSS)||BP(PSP_CTRL_START))tr_start(SC_MENU,0,0.3f,RGBA(0,0,0,255));}
static void d_sp(void){const char*t="HEX 0XDEV";int total=(int)strlen(t),show=(int)(G.srv*total);if(show>total)show=total;int sc=3,fw=TW(t,sc),sx=(SW-fw)/2,sy=(SH-7*sc)/2;
    if(G.spp>=1&&G.spa>0){bD();DC(SW/2,SH/2,G.spr,RGBA(255,255,255,(int)(G.spa*60)),RGBA(0,0,0,0),14);bA();}
    unsigned int tc2=RGBA(255,255,255,255);float fo=0;if(G.spp>=2){float f=mc(G.spf,0,1);tc2=CL(RGBA(255,255,255,255),RGBA(0,255,255,255),mc(f*2,0,1));fo=mc((f-0.5f)*2,0,1);tc2=CA(tc2,1-fo);}
    char b[2]={0,0};int cx=sx,i;for(i=0;i<show;i++){b[0]=t[i];TG(b,cx,sy,sc,tc2,CA(tc2,0.18f));cx+=6*sc;}if(fo>0)DR(0,0,SW,SH,RGBA(0,0,0,(int)(fo*255)));}

static const char*MI[]={"START","SCORES","SETTINGS","CREDITS","EXIT"};
#define MN 5

/* TASK 3: u_mn triggers progress notification once per session when new record reached */
static void u_mn(float dt){
    G.mb+=dt; G.mg+=dt*0.4f;
    st_update(dt); complete_badge_update(dt); gift_box_update(dt); achievement_notify_update(dt);

    /* TASK 3: show progress notification once per session if player set a new record */
    if(!G.progress_notified && G.session_max_level > save_data.max_level_reached && !ach_notify.active){
        int pct=(int)((G.session_max_level/100.0f)*100.0f);
        save_data.max_level_reached=G.session_max_level;
        save_write();
        progress_notify_trigger(pct);
        G.progress_notified=1;
    }

    if(gift_box.panel_open){if(BP(PSP_CTRL_CIRCLE)){gift_box.panel_open=0;snd_play(SFX_MENU_MOVE);}return;}
    if(gift_box.visible&&G.ms==MN-1&&BP(PSP_CTRL_RIGHT)){menu_gift_selected=1;snd_play(SFX_MENU_MOVE);}
    if(menu_gift_selected){if(BP(PSP_CTRL_LEFT)){menu_gift_selected=0;snd_play(SFX_MENU_MOVE);}if(BP(PSP_CTRL_CROSS)){gift_box.panel_open=1;snd_play(SFX_MENU_SEL);}return;}
    if(BP(PSP_CTRL_UP)){G.ms--;if(G.ms<0)G.ms=MN-1;snd_play(SFX_MENU_MOVE);}if(BP(PSP_CTRL_DOWN)){G.ms=(G.ms+1)%MN;snd_play(SFX_MENU_MOVE);}
    int i;for(i=0;i<MN;i++){float tgt=(i==G.ms)?1.2f:1;G.msc[i]=ml(G.msc[i],tgt,dt*10);}G.mcp+=dt*5;
    if(BP(PSP_CTRL_CROSS)){snd_play(SFX_MENU_SEL);switch(G.ms){case 0:G.md=0;tr_start(SC_MODE,1,0.45f,RGBA(0,0,0,255));break;case 1:tr_start(SC_LEADER,0,0.35f,RGBA(0,0,0,255));break;
        case 2:G.ss=0;tr_start(SC_SET,0,0.35f,RGBA(0,0,0,255));break;case 3:G.crs=SH;tr_start(SC_CRED,0,0.35f,RGBA(0,0,0,255));break;case 4:run=0;sceKernelExitGame();break;}}}
static void d_mn(void){unsigned int tc=tc_col(),td=tc_dim(),tg=tc_glw();st_draw();bg_grid(G.mg,td);float bob=sinf(G.mb*2)*5;TGC("CYBER VELOCITY",(int)(23+bob),4,tc,tg);
    if(complete_badge.unlocked)complete_badge_draw(58);int sy=complete_badge.unlocked?85:100,sp=24,i;
    for(i=0;i<MN;i++){int s=(int)(2*G.msc[i]);if(s<2)s=2;int w=TW(MI[i],s),x=(SW-w)/2,y=sy+i*sp;
        if(i==G.ms&&!menu_gift_selected){bD();DR(x-12,y-2,w+24,7*s+4,CA(tc,0.04f));bA();TG(MI[i],x,y,s,RGBA(255,255,255,255),tg);DT(x-18,y+6,x-10,y+2,x-10,y+10,tc);}
        else TG(MI[i],x,y,s,CA(tc,0.3f),CA(tg,0.1f));}TS("V4.5",4,SH-10,1,CA(tc,0.18f));if(gift_box.visible){gift_box_draw();
        if(menu_gift_selected){int bx=SW-45,by=SH-45;float p=0.5f+sinf(G.t*4)*0.5f;WP(bx+17,by+15,25,8,G.t*2,CA(RGBA(255,215,0,255),p),CA(RGBA(255,200,50,255),p*0.3f));TC2("X TO OPEN",SH-12,1,CA(tc,p));}}achievement_notify_draw();}

static void u_ld(float dt){(void)dt;st_update(dt);if(BP(PSP_CTRL_CIRCLE)||BP(PSP_CTRL_CROSS)){snd_play(SFX_MENU_MOVE);tr_start(SC_MENU,0,0.35f,RGBA(0,0,0,255));}}
static void d_ld(void){unsigned int tc=tc_col(),tg=tc_glw();st_draw();bg_grid(G.mg,tc_dim());DR(0,0,SW,SH,RGBA(0,0,0,180));TGC(L(STR_LEADERBOARD),25,3,tc,tg);int i;
    for(i=0;i<LEADERBOARD_SIZE;i++){int y=70+i*30;char rank[8],score[16];sprintf(rank,"%d.",i+1);i2s(save_data.high_scores[i],score);
        unsigned int rc=i==0?RGBA(255,215,0,255):i==1?RGBA(192,192,192,255):i==2?RGBA(205,127,50,255):CA(tc,0.6f);TG(rank,100,y,2,rc,CA(rc,0.2f));
        if(save_data.high_scores[i]>0)TG(score,140,y,2,RGBA(255,255,255,255),tg);else TG("---",140,y,2,CA(tc,0.3f),CA(tg,0.1f));}TC2("CIRCLE BACK",SH-14,1,CA(tc,0.3f));}

static void u_md(float dt){(void)dt;st_update(dt);if(BP(PSP_CTRL_UP)||BP(PSP_CTRL_DOWN)){G.md=G.md?0:1;snd_play(SFX_MENU_MOVE);}
    if(BP(PSP_CTRL_CROSS)){snd_play(SFX_MENU_SEL);G.ds=1;tr_start(SC_DIFF,0,0.35f,RGBA(0,0,0,255));}if(BP(PSP_CTRL_CIRCLE)){snd_play(SFX_MENU_MOVE);tr_start(SC_MENU,0,0.35f,RGBA(0,0,0,255));}}
static void d_md(void){unsigned int tc=tc_col(),tg=tc_glw();st_draw();bg_grid(G.mg,tc_dim());DR(0,0,SW,SH,RGBA(0,0,0,165));TGC(L(STR_SELECT_MODE),25,3,tc,tg);
    const char*md[]={L(STR_INFINITY),L(STR_CAMPAIGN)};int i;for(i=0;i<2;i++){int y=90+i*50;if(i==G.md){bD();DR(32,y-3,SW-64,40,CA(tc,0.04f));bA();TG(md[i],58,y,3,RGBA(255,255,255,255),tg);}else TG(md[i],58,y,3,CA(tc,0.28f),CA(tg,0.07f));}TC2("X SELECT  O BACK",SH-14,1,CA(tc,0.3f));}

static void u_df(float dt){(void)dt;st_update(dt);if(BP(PSP_CTRL_UP)){G.ds--;if(G.ds<0)G.ds=2;snd_play(SFX_MENU_MOVE);}if(BP(PSP_CTRL_DOWN)){G.ds=(G.ds+1)%3;snd_play(SFX_MENU_MOVE);}
    if(BP(PSP_CTRL_CROSS)){snd_play(SFX_MENU_SEL);G.diff=(Difficulty)G.ds;G.ship_sel=0;tr_start(SC_SHIP,0,0.35f,RGBA(0,0,0,255));}if(BP(PSP_CTRL_CIRCLE)){snd_play(SFX_MENU_MOVE);tr_start(SC_MODE,0,0.35f,RGBA(0,0,0,255));}}
static void d_df(void){unsigned int tc=tc_col(),tg=tc_glw();st_draw();bg_grid(G.mg,tc_dim());DR(0,0,SW,SH,RGBA(0,0,0,180));TGC(L(STR_DIFFICULTY),25,3,tc,tg);
    const char*nm[]={L(STR_EASY),L(STR_MEDIUM),L(STR_HARD)};unsigned int cl[]={RGBA(100,255,100,255),RGBA(255,200,50,255),RGBA(255,80,80,255)};int i;
    for(i=0;i<3;i++){int y=70+i*50;unsigned int c=cl[i];if(i==G.ds){bD();DR(30,y-5,SW-60,40,CA(c,0.08f));bA();TG(nm[i],58,y,3,c,CA(c,0.3f));}else TG(nm[i],58,y,3,CA(c,0.35f),CA(c,0.08f));}TC2("X SELECT  O BACK",SH-12,1,CA(tc,0.3f));}

static void u_sh(float dt){G.ship_anim+=dt;st_update(dt);
    if(BP(PSP_CTRL_LEFT)){do{G.ship_sel--;if(G.ship_sel<0)G.ship_sel=SHIP_COUNT-1;}while(!ship_is_unlocked(G.ship_sel)&&G.ship_sel!=0);snd_play(SFX_MENU_MOVE);}
    if(BP(PSP_CTRL_RIGHT)){int start=G.ship_sel;do{G.ship_sel=(G.ship_sel+1)%SHIP_COUNT;}while(!ship_is_unlocked(G.ship_sel)&&G.ship_sel!=start);snd_play(SFX_MENU_MOVE);}
    if(BP(PSP_CTRL_CROSS)&&ship_is_unlocked(G.ship_sel)){snd_play(SFX_MENU_SEL);G.ship_type=(ShipType)G.ship_sel;g_init();
        if(G.md==0)G.gm=GM_INF;else{G.gm=GM_CAMP;start_lv(1);}tr_start(SC_GAME,2,0.45f,RGBA(255,255,255,255));}
    if(BP(PSP_CTRL_CIRCLE)){snd_play(SFX_MENU_MOVE);tr_start(SC_DIFF,0,0.35f,RGBA(0,0,0,255));}}
static void d_sh(void){unsigned int tc=tc_col(),tg=tc_glw();st_draw();bg_grid(G.mg,tc_dim());DR(0,0,SW,SH,RGBA(0,0,0,175));TGC(L(STR_SELECT_SHIP),20,3,tc,tg);
    int i;float sx=SW/2-((SHIP_COUNT-1)*55)/2;for(i=0;i<SHIP_COUNT;i++){float x=sx+i*55,y=115;int ul=ship_is_unlocked(i);
        unsigned int c=(i==G.ship_sel)?(ul?tc:RGBA(100,100,100,255)):(ul?CA(tc,0.35f):RGBA(60,60,60,255));float sc=(i==G.ship_sel)?1.3f:0.8f;draw_ship_type((ShipType)i,x,y,c,sc);
        if(!ul)TS("LOCK",(int)x-TW("LOCK",1)/2,(int)y+20,1,RGBA(255,50,50,200));}
    if(ship_is_unlocked(G.ship_sel))TGC(SHIP_INFOS[G.ship_sel].name,165,3,RGBA(255,255,255,255),tg);else TGC("LOCKED",165,3,RGBA(255,50,50,255),RGBA(255,0,0,25));TC2("X START  O BACK",SH-14,1,CA(tc,0.3f));}

static void u_st(float dt){(void)dt;st_update(dt);if(BP(PSP_CTRL_UP)){G.ss--;if(G.ss<0)G.ss=3;snd_play(SFX_MENU_MOVE);}if(BP(PSP_CTRL_DOWN)){G.ss=(G.ss+1)%4;snd_play(SFX_MENU_MOVE);}
    if(BP(PSP_CTRL_CROSS)||BP(PSP_CTRL_LEFT)||BP(PSP_CTRL_RIGHT)){snd_play(SFX_MENU_MOVE);switch(G.ss){case 0:G.sp=!G.sp;break;case 1:G.st=(Theme)((G.st+1)%TH_NUM);break;
        case 2:G.sf=!G.sf;break;case 3:G.lang=(Language)((G.lang+1)%LANG_COUNT);save_data.language=G.lang;save_write();break;}}
    if(BP(PSP_CTRL_CIRCLE)){snd_play(SFX_MENU_MOVE);tr_start(SC_MENU,0,0.35f,RGBA(0,0,0,255));}}
static void d_st(void){unsigned int tc=tc_col(),tg=tc_glw();d_mn();DR(0,0,SW,SH,RGBA(0,0,0,180));int bx=48,by=38,bw=SW-96,bh=200;DR(bx,by,bw,bh,RGBA(5,5,10,230));TGC(L(STR_SETTINGS),by+10,3,tc,tg);
    const char*lb[]={L(STR_PARTICLES),L(STR_THEME),L(STR_SHOW_FPS),L(STR_LANGUAGE)};const char*vl[4];vl[0]=G.sp?L(STR_HIGH):L(STR_LOW);
    const char*tn[]={"CYAN","MAGENTA","GREEN","GOLD"};vl[1]=tn[G.st%TH_NUM];vl[2]=G.sf?L(STR_ON):L(STR_OFF);vl[3]=LANG_NAMES[G.lang];
    int oy=by+48,i;for(i=0;i<4;i++){int y=oy+i*30;unsigned int c=(i==G.ss)?RGBA(255,255,255,255):CA(tc,0.38f),gc=(i==G.ss)?tg:CA(tg,0.1f);TG(lb[i],bx+14,y,2,c,gc);
        char vb[24];vb[0]='[';strcpy(vb+1,vl[i]);strcat(vb,"]");int vw=TW(vb,2);TG(vb,bx+bw-vw-14,y,2,c,gc);}TC2("CIRCLE BACK",by+bh-18,1,CA(tc,0.3f));}

static void u_cr(float dt){G.crs-=dt*28;st_update(dt);if(BP(PSP_CTRL_CIRCLE)||BP(PSP_CTRL_CROSS)||G.crs<-450)tr_start(SC_MENU,0,0.35f,RGBA(0,0,0,255));}
static void d_cr(void){unsigned int tc=tc_col(),tg=tc_glw();DR(0,0,SW,SH,RGBA(2,2,5,255));const char*ln[]={"CYBER VELOCITY V4.5","","CODED BY","HEX 0XDEV INC","","FEATURES","5 SHIPS","BOSS BATTLES","CHEAT CODES","LEADERBOARD","ACHIEVEMENTS","","THANK YOU"};
    int n=13,i;for(i=0;i<n;i++){int y=(int)(G.crs+i*20);if(y>-16&&y<SH+16&&strlen(ln[i])>0){float a=1;if(y<22)a=(y+16.0f)/38;if(y>SH-22)a=(SH+16.0f-y)/38;if(a<0)a=0;TGC(ln[i],y,2,CA(tc,a),CA(tg,a*0.3f));}}}

static void u_pa(float dt){(void)dt;G.ship_anim+=dt;if(BP(PSP_CTRL_UP)){G.ps=0;snd_play(SFX_MENU_MOVE);}if(BP(PSP_CTRL_DOWN)){G.ps=1;snd_play(SFX_MENU_MOVE);}
    if(BP(PSP_CTRL_CROSS)||BP(PSP_CTRL_START)){snd_play(SFX_MENU_SEL);if(G.ps==0)G.sc=SC_GAME;else{cheat_reset_all();tr_start(SC_MENU,0,0.35f,RGBA(0,0,0,255));}}}
static void d_pa(void){unsigned int tc=tc_col(),tg=tc_glw();st_draw();bg_tunnel(G.gt,RGBA(55,55,55,255));int i;for(i=0;i<LIM_O;i++){if(!ob[i].on)continue;WP(ob[i].x,ob[i].y,ob[i].sz,ob[i].si,ob[i].r,RGBA(70,70,70,255),RGBA(30,30,30,255));}
    for(i=0;i<LIM_E;i++){if(!em[i].on)continue;WP(em[i].x,em[i].y,em[i].sz,em[i].si,0,RGBA(70,70,70,255),RGBA(30,30,30,255));}DR(0,0,SW,SH,RGBA(0,0,0,165));TGC(L(STR_PAUSED),55,4,tc,tg);
    draw_ship_type(G.ship_type,SW/2,120,tc,1.0f);TC2(SHIP_INFOS[G.ship_type].name,150,1,CA(tc,0.5f));const char*it[]={L(STR_RESUME),L(STR_QUIT)};
    for(i=0;i<2;i++){int y=175+i*22;if(i==G.ps){int w=TW(it[i],2),x=(SW-w)/2;DT(x-9,y+3,x-9,y+11,x-2,y+7,tc);TGC(it[i],y,2,RGBA(255,255,255,255),tg);}else TGC(it[i],y,2,CA(tc,0.3f),CA(tg,0.1f));}}

static void u_ov(float dt){(void)dt;G.ship_anim+=dt;st_update(dt);if(BP(PSP_CTRL_CROSS)){snd_play(SFX_MENU_SEL);cheat_reset_all();g_init();G.ship_type=(ShipType)G.ship_sel;if(G.gm==GM_CAMP)start_lv(G.lv);tr_start(SC_GAME,2,0.45f,RGBA(255,255,255,255));}
    if(BP(PSP_CTRL_CIRCLE)){snd_play(SFX_MENU_MOVE);cheat_reset_all();tr_start(SC_MENU,0,0.45f,RGBA(0,0,0,255));}}
static void d_ov(void){unsigned int tc=tc_col(),tg=tc_glw();DR(0,0,SW,SH,RGBA(5,0,0,255));bD();float p=0.5f+sinf(G.t*3)*0.5f;DR(0,0,SW,SH,RGBA(35,0,0,(int)(p*18)));bA();
    TGC(L(STR_GAME_OVER),60,4,RGBA(255,30,30,255),RGBA(255,0,0,35));char b[28]="SCORE: ";char n[12];i2s(G.scr,n);strcat(b,n);TGC(b,110,2,tc,tg);
    if(G.gm==GM_CAMP){char lb[16]="LEVEL: ";char ln[4];i2s(G.lv,ln);strcat(lb,ln);TC2(lb,135,2,CA(tc,0.4f));}char cb[20]="BEST COMBO: ";char cn[4];i2s(G.mcmb,cn);strcat(cb,cn);TC2(cb,155,2,CA(tc,0.3f));
    TC2("X RETRY",190,2,CA(tc,0.4f));TC2("O MENU",210,2,CA(tc,0.28f));}

static void u_wn(float dt){(void)dt;st_update(dt);G.ship_anim+=dt;if(BP(PSP_CTRL_CROSS))tr_start(SC_MENU,1,0.7f,RGBA(0,0,0,255));}
static void d_wn(void){unsigned int tc=tc_col(),tg=tc_glw();DR(0,0,SW,SH,RGBA(2,2,5,255));st_draw();if(G.frm%5==0){float fx=rr(35,SW-35),fy=rr(20,130);int i;for(i=0;i<4;i++){float a=rf()*PI2;p_em(fx,fy,cosf(a)*rr(20,80),sinf(a)*rr(20,80),rr(0.3f,0.7f),rr(2,3),RGBA(rand()%256,rand()%256,255,255));}}
    p_draw();TGC(L(STR_VICTORY),40,4,RGBA(255,200,50,255),RGBA(255,200,50,40));TGC("100 LEVELS CLEARED",80,2,tc,tg);char sb[28]="SCORE: ";char sn[12];i2s(G.scr,sn);strcat(sb,sn);TGC(sb,120,2,RGBA(255,255,255,255),tg);
    TC2(SHIP_INFOS[G.ship_type].name,150,1,CA(tc,0.4f));TC2(L(STR_PRESS_X),200,2,CA(tc,0.4f));}

/* ========== GAME UPDATE ========== */
static void u_gm(float dt){
    const DiffConfig*dc=&DIFF_CONFIGS[G.diff];float ed=dt;if(G.slw>0){ed=dt*0.35f;G.slw-=dt;if(G.slw<0)G.slw=0;}
    st_update(ed);G.ship_anim+=dt;cheat_process_input();cheat_update(dt);
    
    if(!G.alv){G.death_timer+=dt;if(!G.death_snd_played){snd_play_prio(SFX_DIE,1.0f,SFX_PRIO_CRIT);G.death_snd_played=1;trigger_screen_shake(12.0f);}
        s_upd(ed);p_upd(ed);e_upd(ed);if(G.death_timer>1.5f&&!s_any()){save_add_score(G.scr);tr_start(SC_OVER,0,0.5f,RGBA(0,0,0,255));}return;}

    G.gt+=ed;G.dif=1.0f+logf(1.0f+G.gt*dc->scaling_rate)*2.0f;if(G.dif>4.0f)G.dif=4.0f;
    if(G.shi){G.shit-=dt;if(G.shit<=0){G.shi=0;G.shit=0;}}
    if(G.rap){G.rapt-=dt;if(G.rapt<=0){G.rap=0;G.frt=0.13f;}}
    if(G.spr2){G.sprt-=dt;if(G.sprt<=0)G.spr2=0;}
    if(G.cmb>0){G.cmbt-=dt;if(G.cmbt<=0)G.cmb=0;}
    if(G.fla>0){G.fla-=dt*3.5f;if(G.fla<0)G.fla=0;}
    if(G.ppt>0)G.ppt-=dt*2;

    float ax=SX(),ay=SY();G.ptx+=ax*200*ed;G.pty+=ay*200*ed;
    if(BH(PSP_CTRL_LEFT))G.ptx-=180*ed;if(BH(PSP_CTRL_RIGHT))G.ptx+=180*ed;
    if(BH(PSP_CTRL_UP))G.pty-=180*ed;if(BH(PSP_CTRL_DOWN))G.pty+=180*ed;
    G.ptx=mc(G.ptx,28,SW-28);G.pty=mc(G.pty,22,SH-20);G.px=ml(G.px,G.ptx,ed*13);G.py=ml(G.py,G.pty,ed*13);

    G.fcd-=dt;if(BH(PSP_CTRL_CROSS)||BH(PSP_CTRL_RTRIGGER)){if(G.fcd<=0){unsigned int bc=tc_col();b_fire(G.px,G.py-15,-360,bc);
        if(G.spr2){b_fire(G.px-7,G.py-11,-340,bc);b_fire(G.px+7,G.py-11,-340,bc);snd_play(SFX_SHOOT2);}else snd_play(SFX_SHOOT);G.fcd=G.frt;}}
    if(BP(PSP_CTRL_LTRIGGER)||BP(PSP_CTRL_TRIANGLE)||BP(PSP_CTRL_SQUARE))use_bomb();

    if(G.gm==GM_INF){G.spd=85+G.gt*1.5f+sinf(G.gt*0.1f)*10;if(G.spd>250)G.spd=250;G.scd-=ed;
        if(G.scd<=0){o_sp();if(G.gt>3.5f){EType et=ET_BAS;int r=rand()%100;if(r<(int)mc((G.gt-18)*1,0,15))et=ET_TNK;else if(r<(int)mc((G.gt-10)*1.5f,0,20))et=ET_FST;
            else if(r<(int)mc((G.gt-3)*2,0,25))et=ET_SHT;else if(r<(int)mc(G.gt*1.5f,0,35))et=ET_ZIG;en_sp(et,rr(40,SW-40),-25,1+(int)(G.gt*0.06f));}
            G.scd=mc(rr(0.35f,0.9f)/G.dif,0.25f*dc->spawn_rate_mult,1.2f);}}
    else{G.spd=72+G.lv*3.5f;LD L=get_lv(G.lv);
        if(!G.lvc){G.scd-=ed;if(G.scd<=0&&G.esp<G.etot){en_sp(pick_et(&L),rr(40,SW-40),-25,G.lv);G.esp++;G.scd=L.srt;}
            if(G.lv==100&&G.esp>=G.etot&&!G.boss_spawned_this_level){int any=0,ii;for(ii=0;ii<LIM_E;ii++)if(em[ii].on)any=1;
                if(!any){dialogue_init_with_boss_delay();G.sc=SC_CINEMATIC;return;}}
            else if(L.boss&&G.esp>=G.etot&&!G.boss_spawned_this_level){int any=0,ii;for(ii=0;ii<LIM_E;ii++)if(em[ii].on&&em[ii].tp!=ET_BOS&&em[ii].tp!=ET_FINAL)any=1;
                if(!any){en_sp(ET_BOS,SW/2,-65,G.lv);G.boss_spawned_this_level=1;G.ba=1;snd_play_prio(SFX_BOSS,1.0f,SFX_PRIO_HIGH);
                    if(G.lv==10&&!achievements[ACH_FIRST_BOSS].unlocked)achievement_unlock(ACH_FIRST_BOSS);}}
            if(G.esp>=G.etot){int aa=0,ii;for(ii=0;ii<LIM_E;ii++)if(em[ii].on)aa=1;if(!aa){G.lvc=1;G.lct=0;G.slw=0.4f;G.fla=0.5f;G.flc=tc_col();snd_play(SFX_LEVELUP);
                if(G.no_damage_this_level&&!achievements[ACH_PERFECT_LEVEL].unlocked)achievement_unlock(ACH_PERFECT_LEVEL);}}}
        else{G.lct+=dt;if(G.lct>1.5f){if(G.lv>=100){G.final_boss_defeated=1;cinematic_init();G.sc=SC_CINEMATIC;}
            else{if(G.lv%10==0)warp_start_post_boss(G.lv+1,G.lv);else warp_start(G.lv+1);G.sc=SC_WARP;}}}
        if(G.frm%75==0&&!G.lvc)o_sp();}

    o_upd(ed);en_upd(ed);b_upd(ed);eb_upd(ed);pw_upd(ed);e_upd(ed);

    {int i;for(i=0;i<LIM_O;i++){if(!ob[i].on||!G.alv)continue;float dx=G.px-ob[i].x,dy=G.py-ob[i].y,ds=dx*dx+dy*dy,hd=ob[i].sz*0.6f+8;
        if(ds<hd*hd){if(G.shi){G.shi=0;G.shit=0;ob[i].on=0;e_sp(ob[i].x,ob[i].y,15,tc_col());snd_play_prio(SFX_SHIELD,1.0f,SFX_PRIO_HIGH);}
            else if(!cheat.god_mode){G.no_damage_this_level=0;goto die;}}}}
    {int bi,ei;for(bi=0;bi<LIM_B;bi++){if(!bu[bi].on)continue;for(ei=0;ei<LIM_E;ei++){if(!em[ei].on)continue;
        float dx=bu[bi].x-em[ei].x,dy=bu[bi].y-em[ei].y,ds=dx*dx+dy*dy,hd=em[ei].sz+3;if(ds<hd*hd){bu[bi].on=0;em[ei].hp-=1;G.shk=mc(G.shk+0.7f,0,3);snd_play(SFX_HIT);
            if(em[ei].hp<=0){if(em[ei].tp==ET_BOS||em[ei].tp==ET_FINAL){snd_play_prio(SFX_EXPLODE_BIG,1.0f,SFX_PRIO_HIGH);trigger_screen_shake(10.0f);}else snd_play(SFX_EXPLODE);
                e_sp(em[ei].x,em[ei].y,em[ei].sz+7,em[ei].c);int pts=10;switch(em[ei].tp){case ET_SHT:pts=20;break;case ET_ZIG:pts=15;break;case ET_FST:pts=12;break;
                    case ET_TNK:pts=40;break;case ET_BOS:pts=500+(G.lv*5);break;case ET_FINAL:pts=2000;break;default:break;}
                G.cmb++;G.cmbt=2;if(G.cmb>G.mcmb)G.mcmb=G.cmb;pts*=(1+G.cmb/4);G.scr+=pts;G.ekl++;G.ppv=pts;G.ppx=em[ei].x;G.ppy=em[ei].y;G.ppt=1;
                if(rand()%100<12)pw_sp(em[ei].x,em[ei].y,(PwType)(rand()%4));if(em[ei].tp==ET_BOS||em[ei].tp==ET_FINAL){G.ba=0;G.slw=0.8f;G.shk=7;}em[ei].on=0;}break;}}}}
    {int ei;for(ei=0;ei<LIM_E;ei++){if(!em[ei].on||!G.alv)continue;float dx=G.px-em[ei].x,dy=G.py-em[ei].y,ds=dx*dx+dy*dy,hd=em[ei].sz+7;
        if(ds<hd*hd){if(G.shi){G.shi=0;G.shit=0;snd_play_prio(SFX_SHIELD,1.0f,SFX_PRIO_HIGH);em[ei].hp-=3;if(em[ei].hp<=0){em[ei].on=0;G.scr+=15;e_sp(em[ei].x,em[ei].y,15,em[ei].c);G.ekl++;}}
            else if(!cheat.god_mode){G.no_damage_this_level=0;goto die;}}}}
    {int i;for(i=0;i<LIM_EB;i++){if(!eb[i].on||!G.alv)continue;float dx=G.px-eb[i].x,dy=G.py-eb[i].y;if(dx*dx+dy*dy<100){eb[i].on=0;
        if(G.shi){G.shi=0;G.shit=0;snd_play_prio(SFX_SHIELD,1.0f,SFX_PRIO_HIGH);}else if(!cheat.god_mode){G.no_damage_this_level=0;goto die;}}}}
    {int i;for(i=0;i<LIM_PW;i++){if(!pw[i].on)continue;float dx=G.px-pw[i].x,dy=G.py-pw[i].y;if(dx*dx+dy*dy<196){pw[i].on=0;snd_play(SFX_POWERUP);
        switch(pw[i].tp){case PW_SH:G.shi=1;G.shit=dc->player_shield_dur;break;case PW_RP:G.rap=1;G.rapt=5;G.frt=0.05f;break;case PW_SP:G.spr2=1;G.sprt=7;break;case PW_BM:G.bmb++;if(G.bmb>3)G.bmb=3;break;}
        e_sp(pw[i].x,pw[i].y,10,RGBA(255,255,255,255));G.fla=0.12f;G.flc=RGBA(255,255,255,255);}}}

    if(G.frm%3==0)t_add(G.px+rr(-2,2),G.py+12+rr(0,2),rr(2,4),tc_col());
    if(G.frm%4==0)p_em(G.px+rr(-3,3),G.py+13,rr(-12,12),rr(15,45),rr(0.12f,0.3f),rr(1,2),RGBA(255,170,60,255));
    t_upd(ed);p_upd(ed);

    if(G.shk>0){G.shx=(rf()-0.5f)*G.shk*2;G.shy=(rf()-0.5f)*G.shk*2;G.shk*=0.88f;if(G.shk<0.15f)G.shk=0;}else{G.shx=G.shy=0;}
    G.dst+=G.spd*ed;if(G.gm==GM_INF){int nd=(int)(G.dst*0.07f);if(nd>G.scr)G.scr=nd;}
    if(BP(PSP_CTRL_START)){G.ps=0;G.sc=SC_PAUSE;}
    
    if(G.mcmb>=50&&!achievements[ACH_COMBO_MASTER].unlocked)achievement_unlock(ACH_COMBO_MASTER);
    if(G.gm==GM_INF&&G.spd>=200&&!achievements[ACH_SPEED_DEMON].unlocked)achievement_unlock(ACH_SPEED_DEMON);
    if(G.gm==GM_CAMP&&G.lv>=50&&!achievements[ACH_HALF_WAY].unlocked)achievement_unlock(ACH_HALF_WAY);
    if(G.bomb_kills>=10&&!achievements[ACH_BOMB_EXPERT].unlocked)achievement_unlock(ACH_BOMB_EXPERT);
    goto skip;

die:G.alv=0;G.shk=9;G.slw=1.2f;G.death_timer=0;G.death_snd_played=0;snd_stop_low_priority();s_sp(G.px,G.py,tc_col());cheat_reset_all();
    {int j,pc=G.sp?18:7;for(j=0;j<pc;j++){float a=rf()*PI2,sp=rr(30,180);p_em(G.px+rr(-4,4),G.py+rr(-4,4),cosf(a)*sp,sinf(a)*sp,rr(0.3f,1),rr(2,4),tc_col());}}
    G.fla=0.6f;G.flc=RGBA(255,80,80,255);
skip:;
}

/* ========== GAME DRAW ========== */
static void d_gm(void){
    unsigned int tc=tc_col(),tg=tc_glw();sceGuOffset(2048-SW/2+(int)G.shx,2048-SH/2+(int)G.shy);
    st_draw();bg_tunnel(G.gt,tc_dim());t_draw();o_draw();en_draw();b_draw();eb_draw();pw_draw();
    if(G.alv)draw_ship(G.px,G.py,tc);p_draw();s_draw();e_draw();sceGuOffset(2048-SW/2,2048-SH/2);

    char b[28]="SCORE:";char n[12];i2s(G.scr,n);strcat(b,n);TG(b,7,3,2,tc,tg);
    const DiffConfig*dc=&DIFF_CONFIGS[G.diff];unsigned int diffCol=G.diff==DIFF_EASY?RGBA(100,255,100,180):G.diff==DIFF_MEDIUM?RGBA(255,200,50,180):RGBA(255,80,80,180);
    TS(dc->name,SW-TW(dc->name,1)-5,3,1,diffCol);TS(SHIP_INFOS[G.ship_type].name,7,SH-10,1,CA(tc,0.35f));

    if(G.gm==GM_CAMP){char lb[16]="LV:";char ln[4];i2s(G.lv,ln);strcat(lb,ln);TS(lb,7,19,1,CA(tc,0.5f));int rem=G.etot-G.ekl;if(rem<0)rem=0;char eb2[12]="EN:";char en2[4];i2s(rem,en2);strcat(eb2,en2);TS(eb2,7,28,1,CA(tc,0.3f));}
    else{char sb[12]="SPD:";char sn[8];i2s((int)G.spd,sn);strcat(sb,sn);TS(sb,7,19,1,CA(tc,0.4f));}

    if(G.cmb>1){char cb[16]="COMBO X";char cn[4];i2s(G.cmb,cn);strcat(cb,cn);float caf=mc(G.cmbt,0,1);unsigned int cc=RGBA(255,255,100,(int)(caf*255));int cw=TW(cb,2);TG(cb,SW-cw-6,SH-18,2,cc,CA(cc,0.2f));}
    if(G.bmb>0){char bb[6]="B:";char bn[4];i2s(G.bmb,bn);strcat(bb,bn);TS(bb,SW-TW(bb,1)-5,SH-28,1,RGBA(255,80,80,180));}

    int py=SH-40;if(G.shi)TS("SHIELD",SW-TW("SHIELD",1)-4,py,1,RGBA(100,200,255,180));
    if(G.rap)TS("RAPID",SW-TW("RAPID",1)-4,py-8,1,RGBA(255,255,100,180));
    if(G.spr2)TS("SPREAD",SW-TW("SPREAD",1)-4,py-16,1,RGBA(255,150,50,180));
    if(cheat.god_mode){float gp=0.6f+sinf(G.t*4)*0.4f;TS("GOD",SW-TW("GOD",1)-4,py-24,1,RGBA(255,215,0,(int)(gp*255)));}

    if(G.ppt>0){char pb[12]="+";char pn[8];i2s(G.ppv,pn);strcat(pb,pn);float pa2=mc(G.ppt,0,1);int ppx=(int)G.ppx-TW(pb,1)/2,ppy=(int)(G.ppy-18*(1-G.ppt));TS(pb,ppx,ppy,1,RGBA(255,255,100,(int)(pa2*255)));}
    if(G.lvc){float a=mc(G.lct*2,0,1);DR(0,0,SW,SH,RGBA(0,0,0,(int)(a*70)));if(G.lv%10==0)TGC(L(STR_BOSS_DEFEATED),SH/2-16,3,RGBA(255,200,50,255),RGBA(255,200,50,35));else TGC(L(STR_LEVEL_CLEAR),SH/2-16,3,RGBA(100,255,100,255),RGBA(100,255,100,35));}
    if(G.fla>0){bD();DR(0,0,SW,SH,CA(G.flc,G.fla));bA();}
    if(G.slw>0){float sa=mc(G.slw,0,1);TC2("SLOW",SH-10,1,RGBA(255,255,255,(int)(sa*120)));}
    cheat_draw_notification();achievement_notify_draw();
}

static void u_wp(float dt){G.ship_anim+=dt;G.gt+=dt;warp_update(dt);}
static void d_wp(void){warp_draw();}

static void d_fps(void){if(!G.sf)return;int f=(int)(G.fv+0.5f);char b[10]="FPS:";char n[6];i2s(f,n);strcat(b,n);int w=TW(b,1);TS(b,SW-w-3,14,1,RGBA(255,255,0,160));}

/* ========== MAIN ========== */
int main(void){
    setup_cb();gu_init();snd_init();snd_load_all();save_load();cheat_init();gift_box_init();
    sceCtrlSetSamplingCycle(0);sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

    memset(&G,0,sizeof(GS));G.sc=SC_SPLASH;G.sp=1;G.st=TH_CYAN;G.sf=0;G.frt=0.13f;
    G.diff=DIFF_MEDIUM;G.ds=1;G.ship_type=SHIP_DELTA;G.ship_sel=0;G.max_level_ever=save_data.max_level_reached;
    G.lang=(Language)save_data.language;if(G.lang>=LANG_COUNT)G.lang=LANG_EN;
    /* TASK 3: init session tracking */
    G.session_max_level=0; G.progress_notified=0;
    int i;for(i=0;i<5;i++)G.msc[i]=1;
    p_clr();o_clr();t_clr();s_clr();b_clr();en_clr();eb_clr();pw_clr();e_clr();st_init();
    memset(&g_cinematic,0,sizeof(CinematicState));memset(&g_dialogue,0,sizeof(DialogueState));memset(&g_typewriter,0,sizeof(TypewriterState));
    ach_notify.slide_x=SW+200;ach_notify.target_x=SW-170;

    unsigned int lt=sceKernelGetSystemTimeLow();
    while(run){
        unsigned int now=sceKernelGetSystemTimeLow();float dt=(float)(now-lt)/1000000.0f;
        if(dt>0.05f)dt=0.05f;if(dt<0.0001f)dt=0.0001f;lt=now;
        G.dt=dt;G.t+=dt;G.frm++;G.fa2+=dt;G.fc2++;if(G.fa2>=0.5f){G.fv=(float)G.fc2/G.fa2;G.fc2=0;G.fa2=0;}

        gpo=gp;sceCtrlPeekBufferPositive(&gp,1);tr_upd(dt);if(audio_needs_flush)audio_flush_complete();

        if(!G.tr.act||G.tr.ph==1){
            switch(G.sc){
                case SC_SPLASH:u_sp(dt);break;case SC_MENU:u_mn(dt);break;case SC_MODE:u_md(dt);break;
                case SC_DIFF:u_df(dt);break;case SC_SHIP:u_sh(dt);break;case SC_SET:u_st(dt);break;
                case SC_GAME:u_gm(dt);break;case SC_PAUSE:u_pa(dt);break;case SC_OVER:u_ov(dt);break;
                case SC_WIN:u_wn(dt);break;case SC_CRED:u_cr(dt);break;case SC_WARP:u_wp(dt);break;
                case SC_LEADER:u_ld(dt);break;case SC_CINEMATIC:u_cinematic(dt);break;
                default:break;
            }
        }

        sceGuStart(GU_DIRECT,dl);sceGuClearColor(RGBA(1,1,3,255));sceGuClear(GU_COLOR_BUFFER_BIT);
        sceGuDisable(GU_DEPTH_TEST);sceGuDisable(GU_TEXTURE_2D);sceGuDisable(GU_CULL_FACE);sceGuDisable(GU_LIGHTING);
        sceGuEnable(GU_BLEND);bA();sceGuShadeModel(GU_SMOOTH);sceGuOffset(2048-SW/2,2048-SH/2);

        switch(G.sc){
            case SC_SPLASH:d_sp();break;case SC_MENU:d_mn();break;case SC_MODE:d_md();break;
            case SC_DIFF:d_df();break;case SC_SHIP:d_sh();break;case SC_SET:d_st();break;
            case SC_GAME:d_gm();break;case SC_PAUSE:d_pa();break;case SC_OVER:d_ov();break;
            case SC_WIN:d_wn();break;case SC_CRED:d_cr();break;case SC_WARP:d_wp();break;
            case SC_LEADER:d_ld();break;case SC_CINEMATIC:d_cinematic();break;
            default:break;
        }

        tr_draw();d_fps();achievement_notify_draw();
        sceGuFinish();sceGuSync(0,0);sceDisplayWaitVblankStart();sceGuSwapBuffers();
    }

    snd_term();sceGuTerm();sceKernelExitGame();return 0;
}
