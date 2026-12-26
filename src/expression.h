/* Private to ensemble.c. Fixed-pitch instruments take less excursion;
   plucked strings lean into the pull, winds settle early, bows slide evenly. */
static const struct { float range, curve; } touch[T_VOICES]={
    [T_HARMONIUM]={.28f,.8f}, [T_BANSURI]={.85f,.45f},
    [T_SITAR]={1,-.65f}, [T_VOWEL]={.95f,.25f}, [T_PAD]={.6f,0},
    [T_SAROD]={1,-.15f}, [T_SANTOOR]={.2f,.85f}, [T_VEENA]={1,-.5f},
    [T_SARANGI]={1,0}, [T_SHEHNAI]={.9f,.55f}, [T_RAVANHATTA]={.85f,.1f},
    [T_DOTARA]={.55f,-.35f}, [T_JALTARANG]={.15f,.9f}
};

void ens_expression(int ornament,int depth,int speed,int glide)
{
    static const struct { float low, span, cents; } shape[]={
        {0,0,0}, {.55f,1.65f,115}, {3,6,205}, {2,7,48}
    };
    int m=(unsigned)ornament<4 ? ornament : 0;
    expression.mode=m;
    expression.duration=(int)(rate*limit(glide,0,100)/100+.5f);
    expression.depth=limit(depth,0,100)*shape[m].cents*(.69314718f/120000);
    expression.speed=(uint32_t)(scale*(shape[m].low+shape[m].span*limit(speed,0,100)*.01f));
}

/* One shared trajectory, linear interpolation between 32-frame knots. */
static void ornament_tick(void)
{
    if (!expression.remaining) {
        expression.phase+=32u*expression.speed;
        float x=sine(expression.phase);
        if (expression.mode==1) x*=.68f-.32f*x; /* deeper below centre */
        if (expression.mode==2) x*=1.5f-.5f*x*x; /* dwell at the extremes */
        expression.next=pitch_offset(x*expression.depth);
        expression.delta=(expression.next-expression.offset)*(1.f/32);
        expression.remaining=32;
    }
    if (--expression.remaining) expression.offset+=expression.delta;
    else expression.offset=expression.next;
}

/* Log2 only on transfer. At most eleven octave folds for 8..13000 Hz;
   the odd series for 2*atanh(z) then has |z| <= .172. */
static float interval_octaves(float r)
{
    int n=0;
    while (r>1.414214f) { r*=.5f; ++n; }
    while (r<.707107f) { r*=2; --n; }
    float z=(r-1)/(r+1), q=z*z;
    return n+2.88539008f*z*(1+q*(1.f/3+q*(1.f/5+q/7)));
}

int ens_join(int old_id,int new_id,int voice,float hz,float velocity)
{
    if ((unsigned)old_id>=33*128 || (unsigned)new_id>=33*128 || old_id==new_id ||
        !(hz>0 && velocity>0)) return 0;
    Key *k=0;
    for (int i=0;i<KEYS;i++) {
        Key *v=b.key+i;
        if (!v->active || !v->held) continue;
        if (v->id==new_id) return 0;
        if (v->id==old_id && !v->latched && v->type==voice) k=v;
    }
    if (!k) return 0;
    hz=limit(hz,8,13000);
    int n=expression.duration;
    expression.slide[k-b.key]=(Slide){.left=n,.total=n,.start=k->hz,.end=hz,
        .octaves=interval_octaves(hz/k->hz),.velocity=limit(velocity,0,1)};
    if (!n) k->hz=hz;
    k->step=0; /* invalidate the settled sitar's fixed-frequency shortcut */
    k->id=new_id;
    return 1;
}

static void slide_tick(Key *k,Slide *s)
{
    if (s->velocity) {
        float d=s->velocity-k->velocity;
        if (fabsf(d)<.00005f) { k->velocity=s->velocity; s->velocity=0; }
        else k->velocity+=fast*d;
    }
    if (!s->left) return;
    if (!s->segment) {
        int n=s->segment=s->left<16 ? s->left : 16;
        s->next=s->end;
        if (n<s->left) {
            /* Anchor to absolute elapsed samples, never accumulate tuning error.
               Keep the embedded exp2f argument inside its supported range. */
            float t=(float)(s->total-s->left+n)/s->total;
            float x=s->octaves*(t+touch[k->type].curve*t*(1-t));
            int whole=(int)x;
            float base=whole<0 ? s->start/(1<<-whole) : s->start*(1<<whole);
            s->next=base*exp2f(x-whole);
        }
        s->delta=(s->next-k->hz)/n;
    }
    --s->left;
    if (--s->segment) k->hz+=s->delta;
    else k->hz=s->next;
}
