/* Silent title choreography. The caller owns elapsed time, skip and timeout. */
static int title_abs(int n) { return n < 0 ? -n : n; }

/* Leave a scan-out margin after the last letter settles on slower panels. */
enum { TITLE_STAGGER_MS=175, TITLE_LIFT_MS=480 };
static void title_word(Pixel *p, int ms) {
    /* Title face + extrusion, including the independent macron. Lift from
       behind the horizon. Copy bottom first so the sprite is its own source. */
    static const unsigned char bounds[] = {42,77,118,156,197};
    static const unsigned char lift[] = {56,43,32,22,14,8,4,1,0,0,1,1};
    int crossbar = 0;
    for (int i=0; i<4; ++i) {
        int age = ms-TITLE_STAGGER_MS*i;
        if (age >= TITLE_LIFT_MS) continue;
        int dy = lift[age < 0 ? 0 : age/40];
        int top = i==1 ? 35 : 43;
        if (dy==0) continue;
        for (int y=90; y>=top; --y) {
            for (int x=bounds[i]; x<bounds[i+1]; ++x) {
                Pixel *q = p+240*y+x;
                /* The T overhangs the A's foot by six columns. */
                int src = y-dy;
                if (i==1 && x<83 && src<62) {
                    Pixel edge = x==82 && src>=35 && src<=46 ? q[240*(src-y)] : 0x18c7;
                    if (edge!=0x18c7 && y>=43+crossbar) { *q=edge; continue; }
                    src = y-crossbar;
                    if (src<43 || src>62) src=0;
                }
                *q = src < top ? 0x18c7 : q[240*(src-y)];
            }
        }
        if (!i) crossbar=dy;
    }
    /* Two slanted specular passes, confined to the metal, not the sky. */
    int sweep = ms < 2500 ? ms-1080 : ms-2880;
    if (sweep < 0 || sweep > 1200) return;
    for (int y=35; y<=84; ++y) {
        int x = 32 + sweep/6 + (60-y)/3;
        for (int j=-12; j<=12; ++j) {
            Pixel *q = p+240*y+x+j;
            if (x+j<42 || x+j>196) continue;
            if (*q==0xffb9 || *q==0xff33 || *q==0xfe8d || *q==0xfd07) {
                int d = title_abs(j);
                *q = d<4 ? 0xffff : d<9 ? 0xffdc : *q==0xfd07 ? 0xfe8d : 0xffb9;
            }
        }
    }
}

static void title_lamp(Pixel *p, int x, int tick) {
    static const unsigned char breath[] = {0,1,2,3,4,5,6,6,5,4,4,3,2,1,1,0};
    static const Pixel amber[] = {0x5106,0x5926,0x6126,0x6926,0x6946,0x7146,0x7946};
    int a = breath[tick&15];
    /* Warm the carved halo, leaving rails, chain and glass intact. */
    for (int j=-21; j<=21; ++j) {
        int w = 17 + a/2 - (title_abs(j)>11 ? title_abs(j)-11 : 0);
        for (int k=-w; k<=w; ++k) {
            Pixel *q = p+(90+j)*240+x+k;
            if (*q==0x5106) *q = amber[a];
            else if (*q==0x8167) *q = amber[a]+0x3060;
            else if (*q==0x30c6 && title_abs(k)>12) *q = 0x4106;
        }
    }
    int h = 5+a;
    box(p,x-3,93-h/2,7,h/2+2,0xff33);
    box(p,x-1,95-h,3,h,0xffb9);
    box(p,x+(tick%3)-1,94-h,1,3,0xffff);
    for (int j=-3; j<=3; ++j) {
        int w = 9+a-2*title_abs(j);
        box(p,x+(x<120 ? -5 : 5)-w,169+j,2*w+1,1,amber[a]+(title_abs(j)<2 ? 0x3080 : 0x1020));
    }
    box(p,x+(x<120 ? -5 : 5)-4-a,169,9+2*a,1,0xdb65);
}

static void title_night(Pixel *p, int ms) {
    static const unsigned char glint[][2]={{81,100},{148,28},{64,140},{178,108}};
    for (int i=0; i<4; ++i) {
        int r=4-title_abs((ms/100+4*i)%16-8);
        if (r>0) {
            int x=glint[i][0], y=glint[i][1];
            box(p,x-r+1,y,2*r-1,1,0xffba);
            box(p,x,y-r,1,2*r+1,0xffba);
        }
    }
    /* Short banks of haze pass behind spires and tuning pegs. */
    for (int i=0; i<3; ++i) {
        int x = 47+(ms/44+51*i)%134;
        int y = 95+4*i;
        for (int j=0; j<3; ++j) {
            int w = j==0 ? 4 : j==1 ? 10 : 15;
            for (int k=-w; k<=w; ++k) {
                Pixel *q = p+240*(y+j)+x+k;
                if (*q==0x292a) *q = j==2 ? 0x49ac : 0x396c;
            }
        }
    }
    for (int i=0; i<4; ++i) {
        int x = 29+5*i;
        int lit = ((ms/180+i)&3)<2;
        box(p,x,123,1,6,lit ? 0xff33 : 0xdb65);
        box(p,18+(ms/58+7*i)%12,147+3*i,5+i,1,lit ? 0xdb65 : 0x49ac);
    }
}

static void title_pluck(Pixel *p, int ms) {
    static const signed char bend[] = {0,3,5,3,0,-4,-3,0,3,2,0,-2,-1,0,1,1,0,0};
    int tick = ms/40;
    for (int i=0; i<4; ++i) {
        int phase = (tick+18-2*i)%18;
        int a = bend[phase];
        int offset = 4*i-6;
        int last = 0;
        Pixel c = phase<8 ? 0xffb9 : i==1 || i==2 ? 0xdb65 : 0xfe8d;
        for (int t=3; t<=59; ++t) {
            int x = 58+offset+t, y = 170+offset-t;
            int d = 31-title_abs(t-31);
            /* Rounded standing wave with fixed ends at the two bridges. */
            int v = (d-2)/5;
            if (v>title_abs(a)) v=title_abs(a);
            if (a<0) v=-v;
            Pixel *q = p+240*y+x;
            if (v && (*q==0xfe8d || *q==0xdb65)) *q = 0x5106;
            q[240*v] = c;
            if (v<last) q[240*last] = c;
            last=v;
        }
    }
}

static void title_beat(Pixel *p, int x, int y, int age, int small) {
    if (age>=440) return;
    /* Elliptical wave across the syahi and skin; secondary rim on attack. */
    int r = 3+age/(small ? 24 : 16);
    for (int j=-r/2; j<=r/2; ++j) {
        int d = 2*title_abs(j);
        int w = r-(d<r/2 ? d/4 : d-r/3);
        Pixel c = age<140 ? 0xffff : age<300 ? 0xfd07 : 0xfe90;
        box(p,x-w,y+j,3,1,c);
        box(p,x+w-2,y+j,3,1,c);
        if (d>=r-1) box(p,x-w,y+j,2*w+1,1,c);
    }
    if (age<160) box(p,x-4,y-1,9,3,0xff33);
}

static void title_version(Pixel *p) {
    /* Three columns, one blank column of advance. Keep the release string
       separate from the logo so the animated sky shows through the type. */
    static const uint8_t rows[][5] = {
        {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
        {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},
        {0,5,5,5,2},{0,0,0,0,2}
    };
    const char *s = TALA_VERSION;
    for (int x=165; *s && x<=237; ++s,x+=4) {
        int i = *s=='v' ? 10 : *s=='.' ? 11 : *s-'0';
        if ((unsigned)i >= 12) continue;
        for (int y=0; y<5; ++y)
            for (int j=0; j<3; ++j)
                if (rows[i][y] & (4>>j)) p[(96+y)*240+x+j]=0xffff;
    }
}

static void tala_title(Pixel *p, int ms) {
    if (ms<0) ms=0;
    if (ms>4599) ms=4599;
    sprite(p,concert_art);
    title_word(p,ms);
    title_lamp(p,26,ms/80);
    title_lamp(p,213,ms/80+5);
    title_night(p,ms);
    if (ms>=3*TITLE_STAGGER_MS+TITLE_LIFT_MS) title_version(p);
    title_pluck(p,ms);
    title_beat(p,146,145,ms%960,0);
    title_beat(p,186,133,(ms+480)%960,1);
    text(p,79,218,"PLAY ANY KEY",ms<3600 ? 0xfe8d : 0xffba,1);
    if (ms>=3600) {
        int d = ms<4200 ? (ms-3600)/20 : 30;
        for (int i=0; i<2; ++i) {
            int x = i ? 209-d : 30+d;
            box(p,i ? x : 30,221,d+1,1,0xfd07);
            box(p,x-2,220,5,3,0xfe8d);
            box(p,x,218,1,7,0xffb9);
        }
        box(p,79,229,82,1,0xdb65);
    }
}
