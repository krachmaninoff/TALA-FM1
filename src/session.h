/* Internal to tala.c. Foreground only, exclusive engine and stable buffer.
   V1: TALA, u16 version, u16 size, space-padded name, globals, zero fill
   to 128, 20 patterns, zero fill, CRC-32/ISO-HDLC over all preceding bytes.
   All multibyte values little endian. No pointers or native struct layout. */
enum { SESSION_LINES=128, SESSION_STRIDE=11+16*(2*CHORD+24*2),
       SESSION_END=SESSION_LINES+T_PATTERNS*SESSION_STRIDE,
       SESSION_CRC=T_SESSION_SIZE-4 };
_Static_assert(SESSION_END<=SESSION_CRC && CHORD==3 && FX_PAGES==6 &&
               T_NAME_LEN==12 && T_PATTERNS==20, "review session layout");

static uint32_t session_crc(const uint8_t *p)
{
    uint32_t crc=0xffffffffu;
    for (int i=0;i<SESSION_CRC;i++) {
        crc^=p[i];
        for (int j=0;j<8;j++) crc=(crc>>1)^((crc&1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

static void session_put(uint8_t *p,uint16_t n)
{
    p[0]=(uint8_t)n;
    p[1]=(uint8_t)(n>>8);
}

static int session_get(const uint8_t *p) { return p[0]+256*p[1]; }

static int session_char(int c)
{
    if (c>='a' && c<='z') return c-'a'+'A';
    return (c>='A' && c<='Z') || (c>='0' && c<='9') || c=='-' ? c : ' ';
}

/* One field list for writing, checking and applying. Octave is biased by 3.
   Do not persist open overlays, transport position or held controls. */
static int session_globals(uint8_t *out,const uint8_t *in,int apply)
{
    TalaView *v=&s.v;
    int i=8+T_NAME_LEN;
    if (out) session_put(out+i,v->bpm);
    else {
        int bpm=session_get(in+i);
        if (bpm<20 || bpm>300) return 0;
        if (apply) v->bpm=bpm;
    }
    i+=2;
#define FIELD(member,lo,hi) do { \
    if (out) out[i]=(uint8_t)(v->member+((lo)<0 ? -(lo) : 0)); \
    else { \
        int value=in[i]+((lo)<0 ? (lo) : 0); \
        if (value<(lo) || value>(hi)) return 0; \
        if (apply) v->member=value; \
    } \
    i++; \
} while (0)
    FIELD(sa,36,59); FIELD(mix,0,100); FIELD(pattern,0,T_PATTERNS-1);
    FIELD(motion,0,1); FIELD(voice,0,T_VOICES-1); FIELD(mode,0,T_EXPLORE);
    FIELD(drone,0,3); FIELD(external,0,2); FIELD(octave,-3,3);
    FIELD(scale,0,T_SCALES-1); FIELD(bend_range,1,7); FIELD(lane,0,1);
    FIELD(split,0,1); FIELD(latch_level,0,100); FIELD(bed_level,0,100);
    FIELD(loop_speed,50,200); FIELD(interval,0,3);
    FIELD(articulation,0,2); FIELD(ornament,0,3); FIELD(depth,0,100);
    FIELD(rate,0,100); FIELD(glide,0,100); FIELD(velocity,0,3);
    for (int j=0;j<4;j++) {
        FIELD(fav_scale[j],0,T_SCALES-1); FIELD(fav_pattern[j],0,T_PATTERNS-1);
    }
    FIELD(fx_page,0,FX_PAGES-1); FIELD(bypass,0,(1<<FX_PAGES)-1);
    for (int j=0;j<FX_PAGES;j++) for (int k=0;k<4;k++)
        FIELD(param[j][k],0,(j<=FX_DELAY && k==3) ? 2 : 100);
#undef FIELD
    if (in) while (i<SESSION_LINES) if (in[i++]) return 0;
    return 1;
}

void tala_pack(uint8_t *dst,const char *name)
{
    memset(dst,0,T_SESSION_SIZE);
    memcpy(dst,"TALA",4);
    session_put(dst+4,1);
    session_put(dst+6,T_SESSION_SIZE);
    for (int i=0;i<T_NAME_LEN;i++)
        dst[8+i]=(uint8_t)session_char(name && *name ? *name++ : ' ');
    session_globals(dst,NULL,0);
    uint8_t *p=dst+SESSION_LINES;
    for (int n=0;n<T_PATTERNS;n++) {
        const Line *l=&s.lines[n];
        *p++=(uint8_t)l->cursor;
        session_put(p,s.masks[n]); session_put(p+2,l->occupied);
        session_put(p+4,l->ties); session_put(p+6,l->chords); session_put(p+8,l->bent);
        p+=10;
        for (int i=0;i<16;i++) {
            for (int j=0;j<CHORD;j++) {
                *p++=l->notes[i].pitch[j];
                *p++=l->notes[i].velocity[j];
            }
            for (int j=0;j<24;j++,p+=2) session_put(p,curves[n].cents[i][j]);
        }
    }
    uint32_t crc=session_crc(dst);
    session_put(dst+SESSION_CRC,crc);
    session_put(dst+SESSION_CRC+2,crc>>16);
}

static int session_lines(const uint8_t *p,int apply)
{
    for (int n=0;n<T_PATTERNS;n++) {
        int count=tala_scores[n].grid.counts, valid=(1<<count)-1;
        int cursor=*p++, muted=session_get(p), occupied=session_get(p+2);
        int ties=session_get(p+4), chords=session_get(p+6), bent=session_get(p+8);
        p+=10;
        if (cursor>=count || ((muted|occupied|ties|chords|bent)&~valid) ||
            (ties&occupied) || ties==valid) return 0;
        Line *l=&s.lines[n];
        if (apply) {
            s.masks[n]=muted;
            l->cursor=cursor; l->occupied=occupied; l->ties=ties;
            l->chords=chords; l->bent=bent;
        }
        for (int i=0;i<16;i++) {
            int bit=1<<i, voices=0, moved=0;
            if ((ties&bit) && !((occupied|ties)&(i ? bit>>1 : 1<<(count-1)))) return 0;
            for (int j=0;j<CHORD;j++) {
                int pitch=*p++, vel=*p++;
                if (pitch>127 || vel>127 || (vel ? voices!=j : pitch!=0)) return 0;
                voices+=vel!=0;
                if (apply) {
                    l->notes[i].pitch[j]=(uint8_t)pitch;
                    l->notes[i].velocity[j]=(uint8_t)vel;
                }
            }
            if (!!(occupied&bit)!=(voices>0) || !!(chords&bit)!=(voices>1)) return 0;
            for (int j=0;j<24;j++,p+=2) {
                int cents=session_get(p);
                if (cents>=32768) cents-=65536;
                if (cents < -200 || cents>900) return 0;
                moved|=cents!=0;
                if (apply) curves[n].cents[i][j]=(int16_t)cents;
            }
            /* Erasing a note clears the flag, not its old curve samples. */
            if (!!(bent&bit)!=(moved && ((occupied|ties)&bit))) return 0;
        }
    }
    return 1;
}

int tala_check(const uint8_t *src,char *name)
{
    if (!src || memcmp(src,"TALA",4) || session_get(src+4)!=1 ||
        session_get(src+6)!=T_SESSION_SIZE) return 0;
    uint32_t crc=session_crc(src);
    if (session_get(src+SESSION_CRC)!=(int)(crc&65535) ||
        session_get(src+SESSION_CRC+2)!=(int)(crc>>16)) return 0;
    for (int i=0;i<T_NAME_LEN;i++) if (session_char(src[8+i])!=src[8+i]) return 0;
    if (!session_globals(NULL,src,0) || !session_lines(src+SESSION_LINES,0)) return 0;
    for (int i=SESSION_END;i<SESSION_CRC;i++) if (src[i]) return 0;
    if (name) {
        memcpy(name,src+8,T_NAME_LEN);
        int i=T_NAME_LEN;
        while (i && name[i-1]==' ') --i;
        name[i]=0;
    }
    return 1;
}

static void session_refresh(void)
{
    s.follower=(Follower){0};
    s.v.fx=s.v.focus=0;
    choose(s.v.pattern);
    ens_rack(s.v.param,s.v.bypass);
    config();
}

int tala_unpack(const uint8_t *src)
{
    if (!tala_check(src,NULL)) return 0;
    tala_panic();
    session_globals(NULL,src,1);
    session_lines(src+SESSION_LINES,1);
    session_refresh();
    return 1;
}

void tala_factory(int index)
{
    static const struct {
        uint8_t voice,scale,pattern,bpm,drone,bed,mix,art,orn,depth,rate,glide;
        uint8_t room,decay,echo,chorus;
    } patch[]={
        /* Harmonium practice, airy flute, agile plucks, sustained bowed lead. */
        {T_HARMONIUM,1,1,96,2,58,74,0,0,0,45,20, 14,32,0,0},
        {T_BANSURI,2,0,72,2,48,54,1,1,20,43,26, 29,54,6,0},
        {T_SITAR,4,4,132,0,64,80,0,0,0,55,18, 18,38,12,0},
        {T_SARANGI,5,3,84,3,42,60,2,2,28,37,48, 26,49,0,8}
    };
    if ((unsigned)index>=sizeof patch/sizeof *patch) return;
    tala_panic();
    TalaView *v=&s.v;
    v->mode=T_LIVE;
    v->lane=v->split=v->octave=v->fx_page=v->bypass=v->interval=0;
    v->velocity=0; v->sa=48; v->bend_range=2;
    v->latch_level=v->loop_speed=100;
    v->voice=patch[index].voice; v->scale=patch[index].scale;
    v->pattern=patch[index].pattern; v->bpm=patch[index].bpm;
    v->drone=patch[index].drone; v->bed_level=patch[index].bed;
    v->mix=patch[index].mix; v->articulation=patch[index].art;
    v->ornament=patch[index].orn; v->depth=patch[index].depth;
    v->rate=patch[index].rate; v->glide=patch[index].glide;
    static const int rack[FX_PAGES][4]={
        {0,0,62,0},{0,38,30,0},{50,50,50,50},
        {0,24,42,60},{0,20,60,35},{0,45,30,50}
    };
    memcpy(v->param,rack,sizeof rack);
    v->param[FX_REVERB][0]=patch[index].room;
    v->param[FX_REVERB][1]=patch[index].decay;
    v->param[FX_DELAY][0]=patch[index].echo;
    v->param[FX_CHORUS][0]=patch[index].chorus;
    session_refresh();
}
