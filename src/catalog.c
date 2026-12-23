#include "catalog.h"

const char *tala_voice_name(int i)
{
    static const char *const labels[T_VOICES]={
        "HARMONIUM","BANSURI","SITAR","VOWEL","PAD","SAROD","SANTOOR",
        "VEENA","SARANGI","SHEHNAI","RAVANHATTA","DOTARA","JALTARANG"
    };
    return (unsigned)i<T_VOICES ? labels[i] : "?";
}
const char *tala_pattern_name(int i) {return (unsigned)i<T_PATTERNS?tala_scores[i].name:"?";}
const char *tala_pattern_groups(int i) {return (unsigned)i<T_PATTERNS?tala_scores[i].groups:"";}

/* One transport count per beat. The second stroke lane is optional.
   Local notation keeps the three lanes aligned by group. */
enum { R=T_REST, Tin=T_TIN, Na=T_NA, Dhin=T_DHIN, Dha=T_DHA,
       Ge=T_GE, Ke=T_KE, Ta=T_TA };
enum { C=MUSIC_CLAP, W=MUSIC_WAVE, P=MUSIC_PALM, F=MUSIC_FINGER, U=MUSIC_TURN };

const TalaScore tala_scores[T_PATTERNS] = {
    {{7,1,3,{3,2,2},{W,0,0,C,0,C}},
     {Tin,Tin,Na, Dhin,Na, Dhin,Na},
     {R,Ke,R, R,Ta, R,Ke},
     {103,78,87, 116,80, 110,85}, "RUPAK","RUPAK","3+2+2","023"},
    {{16,1,4,{4,4,4,4},{C,[4]=C,[8]=W,[12]=C}},
     {Dha,Dhin,Dhin,Dha, Dha,Dhin,Dhin,Dha, Dha,Tin,Tin,Ta, Ta,Dhin,Dhin,Dha},
     {R,R,Ke,R, R,Na,R,Ke, R,R,Ke,R, R,Ge,Ta,Ke},
     {121,91,86,99, 114,87,94,96, 103,76,82,91, 109,89,97,105},
     "TINTAL","TINTAL","4+4+4+4","X203"},
    {{10,1,4,{2,3,2,3},{C,[2]=C,[5]=W,[7]=C}},
     {Dhin,Na, Dhin,Dhin,Na, Tin,Na, Dhin,Dhin,Na},
     {R,Ke, R,Ge,R, R,Ta, R,Ke,Na},
     {120,83, 110,91,81, 97,77, 114,96,86}, "JHAPTAL","JHAPTAL","2+3+2+3","X203"},
    {{6,1,2,{3,3},{C,[3]=W}},
     {Dha,Dhin,Na, Dha,Tin,Na}, {R,Ge,R, R,Ke,Ta},
     {116,89,79, 99,76,85}, "DADRA","DADRA","3+3","X0"},
    {{8,1,2,{4,4},{C,[4]=W}},
     {Dha,Ge,Na,Tin, Na,Ke,Dhin,Na}, {R,Na,R,Ke, R,Ta,R,Ge},
     {122,90,98,78, 105,75,108,89}, "KEHARWA","KEHARWA","4+4","X0"},
    {{14,1,4,{3,4,3,4},{C,[3]=C,[7]=W,[10]=C}},
     {Dha,Dhin,R, Dha,Dha,Dhin,R, Ta,Tin,R, Dha,Dha,Dhin,R},
     {R,R,Na, R,Ge,R,R, R,R,Ke, R,Na,R,Ge},
     {119,92,68, 109,89,98,62, 96,78,64, 113,92,104,75},
     "DEEPCHANDI","DEEP","3+4+3+4","X203"},
    {{12,1,6,{2,2,2,2,2,2},{C,[2]=W,[4]=C,[6]=W,[8]=C,[10]=C}},
     {Dhin,Dhin, Dha,Ta, Na,Dhin, Tin,Na, Dha,Ta, Na,Dhin},
     {R,R, Ge,Ke, R,Na, R,R, Ge,Ke, R,Ge},
     {119,96, 99,78, 109,92, 94,75, 112,84, 106,99},
     "EKTAAL","EKTAAL","2+2+2+2+2+2","X02034"},
    {{14,1,4,{5,2,3,4},{C,[5]=C,[7]=W,[10]=C}},
     {Ke,Dha,Tin,Dha,Ta, Dha,R, Ge,Tin,Na, Ta,Ta,Dha,R},
     {R,Ke,R,R,Na, R,R, R,R,Ke, R,Ge,R,Ta},
     {117,93,78,102,85, 121,65, 92,81,74, 108,84,113,72},
     "DHAMAR","DHAMAR","5+2+3+4","X203"},
    /* Suladi counting exercises: palm/fingers, palm/turn, single palm. */
    {{8,1,3,{4,2,2},{P,F,F,F, P,U, P,U}},
     {Dha,Ta,Ke,Na, Dhin,Ta, Ge,Na}, {R,Ke,R,Tin, R,Na, Ta,Ke},
     {120,75,88,79, 111,80, 106,85}, "ADI","ADI","4+2+2","LDD"},
    {{6,1,2,{2,4},{P,U, P,F,F,F}},
     {Ge,Ta, Dha,Ke,Tin,Na}, {Na,R, R,Ta,R,Ke},
     {113,82, 118,74,94,80}, "RUPAKA","RUPAKA","2+4","DL"},
    {{7,1,3,{3,2,2},{P,F,F, P,U, P,U}},
     {Dha,Ke,Ta, Ge,Na, Tin,Ta}, {Na,R,Ke, R,Ta, R,Na},
     {121,78,85, 112,80, 104,88}, "TISRA TRIPUTA","TRIPUTA","3+2+2","LDD"},
    {{5,1,1,{5},{P,F,F,F,F}},
     {Dhin,Ta,Ke,Na,Ta}, {R,Na,R,Ke,Ge},
     {118,74,83,96,80}, "KHANDA EKA","EKA","5","L"},
    {{10,1,3,{4,2,4},{P,F,F,F, P,U, P,F,F,F}},
     {Dha,Na,Ke,Ta, Ge,Tin, Dhin,Ke,Na,Ta}, {R,R,Ta,Na, R,Ke, R,Na,R,Ge},
     {120,81,94,77, 105,84, 114,72,93,86}, "MATYA","MATYA","4+2+4","LDL"},
    {{10,1,3,{7,1,2},{P,F,F,F,F,F,F, P, P,U}},
     {Ge,Na,Ta,Tin,Ke,Na,Ta, Dha, Dhin,Ke}, {R,Ta,R,Ke,R,Ta,Na, R, R,Tin},
     {119,83,77,98,74,92,80, 106, 115,79}, "MISRA JHAMPA","JHAMPA","7+1+2","LAD"},
    {{14,1,4,{5,5,2,2},{P,F,F,F,F, P,F,F,F,F, P,U, P,U}},
     {Dha,Ta,Ke,Tin,Na, Dhin,Na,Ke,Ta,Na, Ge,Ta, Dha,Ke},
     {R,Ke,R,R,Ta, R,Ta,Na,R,R, Na,R, R,Tin},
     {121,80,75,96,84, 111,86,77,91,81, 108,79, 115,88},
     "KHANDA ATA","ATA","5+5+2+2","LLDD"},
    /* Variations and original accent studies. */
    {{8,1,2,{4,4},{C,[4]=W}},
     {Dha,R,Na,Ge, Ta,Ke,R,Na}, {Ke,Ge,Ta,R, Na,R,Dhin,Ke},
     {124,84,100,77, 106,79,96,89}, "KEHARWA LIFT","LIFT","4+4","X0"},
    {{6,1,2,{3,3},{C,[3]=W}},
     {Dha,Ge,R, Tin,Ke,Na}, {R,Ta,Dhin, Na,R,Ge},
     {119,88,92, 101,76,82}, "DADRA REPLY","REPLY","3+3","X0"},
    {{8,1,3,{3,3,2},{C,[3]=C,[6]=W}},
     {Ge,R,Ta, Dha,R,Ke, Na,Tin}, {Na,Ke,R, Ta,Ge,R, Ke,Ta},
     {123,78,91, 116,87,74, 102,86}, "BASS WEAVE","WEAVE","3+3+2","X20"},
    {{9,1,4,{2,2,2,3},{C,[2]=C,[4]=W,[6]=C}},
     {Dhin,Ke, Ge,Na, Tin,R, Dha,Ge,Ta}, {R,Ta, Na,R, Ke,Na, R,Ke,Tin},
     {120,78, 107,83, 95,73, 115,88,93}, "NINE STEPS","NINE","2+2+2+3","X203"},
    {{11,1,4,{3,2,4,2},{C,[3]=W,[5]=C,[9]=C}},
     {Dha,Ke,Na, Tin,Ta, Ge,R,Na,Ke, Dhin,R}, {R,Ta,R, Ke,R, Na,Ge,R,Ta, R,Ke},
     {122,79,93, 98,76, 113,85,96,74, 116,81}, "ELEVEN ECHO","ECHO","3+2+4+2","X023"}
};

enum { FIRST_MELA=25, BANKS=15 };
static const struct { const char *name; uint8_t size, pc[7]; } selections[] = {
    {"CHROMATIC",12,{0}}, /* identity */
    {"BHAIRAV",7,{0,1,4,5,7,8,11}},
    {"YAMAN",7,{0,2,4,6,7,9,11}},
    {"BHUPALI",5,{0,2,4,7,9}},
    {"KAFI",7,{0,2,3,5,7,9,10}},
    {"BHAIRAVI",7,{0,1,3,5,7,8,10}},
    {"BILAWAL",7,{0,2,4,5,7,9,11}},
    {"ASAVARI",7,{0,2,3,5,7,8,10}},
    {"MARWA",6,{0,1,4,6,9,11}},
    {"PURVI",7,{0,1,4,6,7,8,11}},
    {"MIYAN KI TODI",7,{0,1,3,6,7,8,11}},
    {"MALKAUNS",5,{0,3,5,8,10}},
    {"DURGA",5,{0,2,5,7,9}},
    {"DESHKAR",5,{0,2,4,7,9}},
    {"MADHUVANTI",7,{0,2,3,6,7,9,11}},
    {"HAMSADHWANI",5,{0,2,4,7,11}},
    {"MOHANAM",5,{0,2,4,7,9}},
    {"HINDOLAM",5,{0,3,5,8,10}},
    {"SHUDDHA SAVERI",5,{0,2,5,7,9}},
    {"ABHOGI",5,{0,2,3,5,9}},
    {"MADHYAMAVATI",5,{0,2,5,7,10}},
    {"REVATI",5,{0,1,5,7,10}},
    {"VALAJI",5,{0,4,7,9,10}},
    {"AMRITAVARSHINI",5,{0,4,6,7,11}},
    {"SHIVARANJANI",5,{0,2,3,7,9}}
};

static const char *const melas[] = {
    "KANAKANGI","RATNANGI","GANAMURTI","VANASPATI","MANAVATI","TANARUPI",
    "SENAVATI","HANUMATODI","DHENUKA","NATAKAPRIYA","KOKILAPRIYA","RUPAVATI",
    "GAYAKAPRIYA","VAKULABHARANAM","MAYAMALAVAGOWLA","CHAKRAVAKAM","SURYAKANTAM","HATAKAMBARI",
    "JHANKARADHWANI","NATABHAIRAVI","KEERAVANI","KHARAHARAPRIYA","GOURIMANOHARI","VARUNAPRIYA",
    "MARARANJANI","CHARUKESI","SARASANGI","HARIKAMBHOJI","SHANKARABHARANAM","NAGANANDINI",
    "YAGAPRIYA","RAGAVARDHINI","GANGEYABHUSHANI","VAGADHISVARI","SHULINI","CHALANATA",
    "SALAGAM","JALARNAVAM","JHALAVARALI","NAVANEETAM","PAVANI","RAGHUPRIYA",
    "GAVAMBODHI","BHAVAPRIYA","SHUBHAPANTUVARALI","SHADVIDHAMARGINI","SUVARNANGI","DIVYAMANI",
    "DHAVALAMBARI","NAMANARAYANI","KAMAVARDHINI","RAMAPRIYA","GAMANASHRAMA","VISHWAMBHARI",
    "SHYAMALANGI","SHANMUKHAPRIYA","SIMHENDRAMADHYAMAM","HEMAVATI","DHARMAVATI","NEETIMATI",
    "KANTAMANI","RISHABHAPRIYA","LATANGI","VACHASPATI","MECHAKALYANI","CHITRAMBARI",
    "SUCHARITRA","JYOTISWARUPINI","DHATUVARDHANI","NASIKABHUSHANI","KOSALAM","RASIKAPRIYA"
};

static int valid(int index)
{
    return index>=0 && index<T_SCALES ? index : 0;
}

const char *tala_scale_name(int index)
{
    index=valid(index);
    return index<FIRST_MELA ? selections[index].name : melas[index-FIRST_MELA];
}

int tala_scale_size(int index)
{
    index=valid(index);
    return index<FIRST_MELA ? selections[index].size : 7;
}

int tala_scale_pc(int index,int degree)
{
    /* R/G and D/N each choose two ordered pitches from four positions. */
    static const uint8_t pair[6][2]={{1,2},{1,3},{1,4},{2,3},{2,4},{3,4}};
    int m;
    index=valid(index);
    if (degree<0 || degree>=tala_scale_size(index)) return -1;
    if (!index) return degree;
    if (index<FIRST_MELA) return selections[index].pc[degree];
    m=index-FIRST_MELA;
    if (!degree) return 0;
    if (degree<=2) return pair[(m%36)/6][degree-1];
    if (degree==3) return m<36 ? 5 : 6;
    if (degree==4) return 7;
    return 7+pair[m%6][degree-5];
}

int tala_scale_note(int index,int tonic,int key,int octave)
{
    int note;
    index=valid(index);
    if (key<0 || key>127 || octave< -3 || octave>3) return -1;
    if (!index) note=key+12*octave;
    else {
        int n=tala_scale_size(index), offset=key-60, degree=offset%n;
        if (tonic<36 || tonic>59) return -1;
        if (degree<0) degree+=n;
        note=tonic+12*(1+octave+(offset-degree)/n)+tala_scale_pc(index,degree);
    }
    if (note<0) return (note%12+12)%12;
    if (note>127) return 116+(note-116)%12;
    return note;
}

int tala_scale_bank(int index,int delta)
{
    int bank;
    index=valid(index);
    if (!delta) return index;
    bank=index<FIRST_MELA ? (index>=15 ? 2 : index!=0) : 3+(index-FIRST_MELA)/6;
    bank=(bank+delta%BANKS+BANKS)%BANKS;
    return bank<2 ? bank : bank==2 ? 15 : FIRST_MELA+6*(bank-3);
}
