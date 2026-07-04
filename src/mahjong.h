// mahjong.h - Japanese Mahjong (Riichi) Score Calculator Engine
// Supports closed-hand tile selection, yaku detection, fu calculation, and scoring.
#pragma once
#include <cstring>
#include "mj_lang.h"

namespace mj {

constexpr int T = 34; // 34 unique tile types

// Tile indices:
// 0-8:   1m-9m (man/萬子)
// 9-17:  1p-9p (pin/筒子)
// 18-26: 1s-9s (sou/索子)
// 27-30: East, South, West, North (東南西北)
// 31-33: Haku, Hatsu, Chun (白發中)

inline int suit(int t) { return t < 27 ? t / 9 : 3; }
inline int num(int t)  { return t < 27 ? t % 9 : -1; } // 0-indexed (0=1, 8=9)
inline bool isYao(int t)    { return t >= 27 || t % 9 == 0 || t % 9 == 8; }
inline bool isSimple(int t) { return t < 27 && t % 9 > 0 && t % 9 < 8; }
inline bool isJihai(int t)  { return t >= 27; }
inline bool isDragon(int t) { return t >= 31; }
inline bool isWind(int t)   { return t >= 27 && t <= 30; }
inline bool isGreen(int t) {
  return t==19||t==20||t==21||t==23||t==25||t==32; // 2s3s4s6s8s hatsu
}

inline int ru100(int v) { return ((v + 99) / 100) * 100; }
inline int ru10(int v)  { return ((v + 9) / 10) * 10; }

// === Types ===
enum MT { SEQ, TRI }; // sequence (shuntsu), triplet (koutsu)

struct Meld { MT type; int tile; };

struct Decomp {
  int pair;
  Meld m[4];
};

struct YakuInfo {
  char name[32]; // UTF-8 yaku name
  int han;
};

struct GameCond {
  int roundWind; // 27=East, 28=South
  int seatWind;  // 27=East, 28=South, 29=West, 30=North
  bool riichi;
  bool ippatsu;       // 一發
  bool doubleRiichi;  // 雙立直
  bool tsumo;
  int honba;
  int dora;
  // Extra win conditions
  bool rinshan;  // 槓上開花
  bool haitei;   // 海底撈月
  bool houtei;   // 河底撈魚
  bool chankan;  // 槍槓
  bool tenhou;   // 天和 (dealer yakuman)
  bool chiihou;  // 地和 (non-dealer yakuman)
  bool renhou;   // 人和 (yakuman in some rules)
  // Kan info for fu calculation (melds passed as triplets, kans noted here)
  int kanCount;
  int kanTile[4];   // tile index of each kan
  bool kanOpen[4];  // true = minkan (open), false = ankan (closed)
  // Open meld info (for menzen check)
  int openMeldCount; // number of open melds (chi/pon/minkan)
  int openMeldTile[4]; // tile indices of open triplet melds (pon/minkan)
  int openMeldTileCount; // number of entries in openMeldTile
  // Called meld info (for decomposition validation)
  int calledN;           // total number of called melds (chi/pon/kan)
  int calledMeldType[4]; // SEQ=0, TRI=1  (matches MT enum)
  int calledMeldTile[4]; // starting tile index
};

struct Result {
  bool ok;
  bool canWin;  // true if hand forms a valid shape (even without yaku)
  int han, fu;
  const char* limitName;
  int dealerRon, dealerTsumoAll;
  int ndRon, ndTsumoS, ndTsumoD; // non-dealer: small(子), big(親)
  YakuInfo yaku[20];
  int yakuN;
};

// === Decomposition ===
// Find all ways to split a 14-tile hand into 1 pair + 4 melds

static Decomp s_dec[30];
static int s_dn;

static void _findMelds(int h[T], Meld m[], int n) {
  if (n == 4) {
    for (int i = 0; i < T; i++) if (h[i]) return;
    if (s_dn < 30) {
      memcpy(s_dec[s_dn].m, m, sizeof(Meld) * 4);
      s_dn++;
    }
    return;
  }
  int t = 0;
  while (t < T && !h[t]) t++;
  if (t >= T) return;

  // Try triplet
  if (h[t] >= 3) {
    h[t] -= 3;
    m[n] = {TRI, t};
    _findMelds(h, m, n + 1);
    h[t] += 3;
  }
  // Try sequence (numbered tiles only, starting num <= 7)
  if (t < 27 && t % 9 <= 6 && h[t] > 0 && h[t+1] > 0 && h[t+2] > 0) {
    h[t]--; h[t+1]--; h[t+2]--;
    m[n] = {SEQ, t};
    _findMelds(h, m, n + 1);
    h[t]++; h[t+1]++; h[t+2]++;
  }
}

static int decompose(int orig[T]) {
  s_dn = 0;
  int h[T];
  for (int p = 0; p < T; p++) {
    if (orig[p] < 2) continue;
    memcpy(h, orig, sizeof(int) * T);
    h[p] -= 2;
    int saved = s_dn;
    Meld m[4];
    _findMelds(h, m, 0);
    for (int i = saved; i < s_dn; i++) s_dec[i].pair = p;
    if (s_dn >= 30) break;
  }
  return s_dn;
}

// === Wait Type Detection ===
enum WT { RYANMEN, KANCHAN, PENCHAN, SHANPON, TANKI };

static WT detectWait(const Decomp& d, int win) {
  // Check if winning tile completes the pair (tanki)
  if (d.pair == win) return TANKI;

  for (int i = 0; i < 4; i++) {
    const Meld& ml = d.m[i];
    if (ml.type == TRI && ml.tile == win) return SHANPON;
    if (ml.type == SEQ && win >= ml.tile && win <= ml.tile + 2) {
      if (win == ml.tile + 1) return KANCHAN;
      int sn = ml.tile % 9;
      if (sn == 0 && win == ml.tile + 2) return PENCHAN; // 1-2-[3]
      if (sn == 6 && win == ml.tile)     return PENCHAN; // [7]-8-9
      return RYANMEN;
    }
  }
  return RYANMEN;
}

// === Fu Calculation ===
static int calcFu(const Decomp& d, int win, const GameCond& gc) {
  int fu = 20; // base

  // Menzen ron bonus (only for closed hands)
  if (!gc.tsumo && gc.openMeldCount == 0) fu += 10;

  // Meld fu
  for (int i = 0; i < 4; i++) {
    if (d.m[i].type == TRI) {
      int t = d.m[i].tile;
      // Check if this triplet is actually a kan
      bool isKan = false;
      bool kanIsOpen = false;
      for (int k = 0; k < gc.kanCount; k++) {
        if (gc.kanTile[k] == t) {
          isKan = true;
          kanIsOpen = gc.kanOpen[k];
          break;
        }
      }
      if (isKan) {
        // Kan fu: open kan = minko fu × 4, closed kan = anko fu × 4
        if (kanIsOpen)
          fu += isYao(t) ? 16 : 8;   // open kantsu
        else
          fu += isYao(t) ? 32 : 16;  // closed kantsu
      } else {
        // Check if this triplet is from an open meld (pon)
        bool isOpenMeld = false;
        for (int k = 0; k < gc.openMeldTileCount; k++) {
          if (gc.openMeldTile[k] == t) { isOpenMeld = true; break; }
        }
        if (isOpenMeld) {
          // Open pon: always minko
          fu += isYao(t) ? 4 : 2;
        } else {
          // Closed hand triplet: anko if tsumo, or if tile != win
          bool isAnko = gc.tsumo || t != win;
          if (isAnko)
            fu += isYao(t) ? 8 : 4;
          else
            fu += isYao(t) ? 4 : 2;
        }
      }
    }
  }

  // Pair fu
  if (isDragon(d.pair)) fu += 2;
  if (d.pair == gc.roundWind) fu += 2;
  if (d.pair == gc.seatWind) fu += 2;

  // Wait fu
  WT w = detectWait(d, win);
  if (w == KANCHAN || w == PENCHAN || w == TANKI) fu += 2;

  // Tsumo fu
  if (gc.tsumo) fu += 2;

  return ru10(fu);
}

// === Yaku Check Helpers ===

static bool allSeq(const Decomp& d) {
  for (int i = 0; i < 4; i++) if (d.m[i].type != SEQ) return false;
  return true;
}

static bool allTri(const Decomp& d) {
  for (int i = 0; i < 4; i++) if (d.m[i].type != TRI) return false;
  return true;
}

static int countAnko(const Decomp& d, int win, bool tsumo, const GameCond& gc) {
  int c = 0;
  for (int i = 0; i < 4; i++) {
    if (d.m[i].type == TRI) {
      int t = d.m[i].tile;
      // Check if this triplet is from an open meld (pon/minkan)
      bool isOpenMeld = false;
      for (int k = 0; k < gc.openMeldTileCount; k++) {
        if (gc.openMeldTile[k] == t) { isOpenMeld = true; break; }
      }
      if (isOpenMeld) continue; // open melds are never anko
      // For closed hand triplets: anko if tsumo, or if tile != win (ron)
      if (tsumo || t != win) c++;
    }
  }
  return c;
}

// Tanyao: all simples
static bool ckTanyao(int h[T]) {
  for (int i = 0; i < T; i++) if (h[i] > 0 && isYao(i)) return false;
  return true;
}

// Honitsu: one suit + honors
static bool ckHonitsu(int h[T]) {
  int sc[3] = {}; bool hon = false;
  for (int i = 0; i < 27; i++) if (h[i] > 0) sc[i/9]++;
  for (int i = 27; i < T; i++) if (h[i] > 0) hon = true;
  int ns = 0; for (int i = 0; i < 3; i++) if (sc[i]) ns++;
  return ns == 1 && hon;
}

// Chinitsu: pure one suit
static bool ckChinitsu(int h[T]) {
  int sc[3] = {};
  for (int i = 0; i < 27; i++) if (h[i] > 0) sc[i/9]++;
  for (int i = 27; i < T; i++) if (h[i] > 0) return false;
  int ns = 0; for (int i = 0; i < 3; i++) if (sc[i]) ns++;
  return ns == 1;
}

// Honroutou: all terminals + honors
static bool ckHonroutou(int h[T]) {
  for (int i = 0; i < T; i++) if (h[i] > 0 && !isYao(i)) return false;
  return true;
}

// Ittsu: 1-2-3, 4-5-6, 7-8-9 in same suit
static bool ckIttsu(const Decomp& d) {
  for (int s = 0; s < 3; s++) {
    bool a = false, b = false, c = false;
    for (int i = 0; i < 4; i++) {
      if (d.m[i].type != SEQ) continue;
      int t = d.m[i].tile;
      if (t == s*9)   a = true;
      if (t == s*9+3) b = true;
      if (t == s*9+6) c = true;
    }
    if (a && b && c) return true;
  }
  return false;
}

// Sanshoku doujun: same sequence in all 3 suits
static bool ckSanshoku(const Decomp& d) {
  for (int i = 0; i < 4; i++) {
    if (d.m[i].type != SEQ) continue;
    int n = d.m[i].tile % 9;
    bool m = false, p = false, s = false;
    for (int j = 0; j < 4; j++) {
      if (d.m[j].type != SEQ) continue;
      int t = d.m[j].tile;
      if (t % 9 == n) {
        if (t/9==0) m = true;
        if (t/9==1) p = true;
        if (t/9==2) s = true;
      }
    }
    if (m && p && s) return true;
  }
  return false;
}

// Sanshoku doukou: same triplet in all 3 suits
static bool ckSanshokuDk(const Decomp& d) {
  for (int i = 0; i < 4; i++) {
    if (d.m[i].type != TRI || d.m[i].tile >= 27) continue;
    int n = d.m[i].tile % 9;
    bool m = false, p = false, s = false;
    for (int j = 0; j < 4; j++) {
      if (d.m[j].type != TRI || d.m[j].tile >= 27) continue;
      int t = d.m[j].tile;
      if (t%9==n) { if (t/9==0) m=true; if (t/9==1) p=true; if (t/9==2) s=true; }
    }
    if (m && p && s) return true;
  }
  return false;
}

// Chanta: all melds & pair contain terminal/honor, must have honor
static bool ckChanta(const Decomp& d) {
  if (!isYao(d.pair)) return false;
  bool hasJihai = isJihai(d.pair);
  for (int i = 0; i < 4; i++) {
    if (d.m[i].type == TRI) {
      if (!isYao(d.m[i].tile)) return false;
      if (isJihai(d.m[i].tile)) hasJihai = true;
    } else {
      int n = d.m[i].tile % 9;
      if (n != 0 && n != 6) return false;
    }
  }
  return hasJihai;
}

// Junchan: all melds & pair contain terminal (no honors)
static bool ckJunchan(const Decomp& d) {
  if (!isYao(d.pair) || isJihai(d.pair)) return false;
  for (int i = 0; i < 4; i++) {
    if (d.m[i].type == TRI) {
      if (!isYao(d.m[i].tile) || isJihai(d.m[i].tile)) return false;
    } else {
      int n = d.m[i].tile % 9;
      if (n != 0 && n != 6) return false;
    }
  }
  return true;
}

// Iipeiko: two identical sequences
static bool ckIipeiko(const Decomp& d) {
  for (int i = 0; i < 4; i++) {
    if (d.m[i].type != SEQ) continue;
    for (int j = i+1; j < 4; j++) {
      if (d.m[j].type == SEQ && d.m[i].tile == d.m[j].tile) return true;
    }
  }
  return false;
}

// Ryanpeiko: two sets of identical sequences
static bool ckRyanpeiko(const Decomp& d) {
  int st[4], sn = 0;
  for (int i = 0; i < 4; i++) {
    if (d.m[i].type != SEQ) return false;
    st[sn++] = d.m[i].tile;
  }
  // Sort
  for (int i = 0; i < 3; i++)
    for (int j = i+1; j < 4; j++)
      if (st[i] > st[j]) { int tmp = st[i]; st[i] = st[j]; st[j] = tmp; }
  return st[0] == st[1] && st[2] == st[3];
}

// Shousangen: 2 dragon triplets + dragon pair
static bool ckShousangen(const Decomp& d) {
  int dt = 0;
  for (int i = 0; i < 4; i++)
    if (d.m[i].type == TRI && isDragon(d.m[i].tile)) dt++;
  return dt == 2 && isDragon(d.pair);
}

// === Yakuman Checks ===

// Kokushi: one each of 13 orphans + 1 pair
static bool ckKokushi(int h[T]) {
  const int tiles[] = {0,8,9,17,18,26,27,28,29,30,31,32,33};
  bool hasPair = false;
  for (int i = 0; i < 13; i++) {
    if (h[tiles[i]] == 0) return false;
    if (h[tiles[i]] >= 2) hasPair = true;
  }
  int tot = 0;
  for (int i = 0; i < T; i++) tot += h[i];
  return tot == 14 && hasPair;
}

// Daisangen: 3 dragon triplets
static bool ckDaisangen(const Decomp& d) {
  int c = 0;
  for (int i = 0; i < 4; i++)
    if (d.m[i].type == TRI && isDragon(d.m[i].tile)) c++;
  return c == 3;
}

// Tsuuiisou: all honors
static bool ckTsuuiisou(int h[T]) {
  for (int i = 0; i < 27; i++) if (h[i] > 0) return false;
  return true;
}

// Chinroutou: all terminals
static bool ckChinroutou(int h[T]) {
  for (int i = 0; i < T; i++)
    if (h[i] > 0 && !(i < 27 && (i%9==0||i%9==8))) return false;
  return true;
}

// Ryuuiisou: all green tiles
static bool ckRyuuiisou(int h[T]) {
  for (int i = 0; i < T; i++) if (h[i] > 0 && !isGreen(i)) return false;
  return true;
}

// Shousuushii: 3 wind triplets + wind pair
static bool ckShousuushii(const Decomp& d) {
  int wt = 0;
  for (int i = 0; i < 4; i++)
    if (d.m[i].type == TRI && isWind(d.m[i].tile)) wt++;
  return wt == 3 && isWind(d.pair);
}

// Daisuushii: 4 wind triplets
static bool ckDaisuushii(const Decomp& d) {
  int wt = 0;
  for (int i = 0; i < 4; i++)
    if (d.m[i].type == TRI && isWind(d.m[i].tile)) wt++;
  return wt == 4;
}

// Chuuren poutou: 1112345678999 + 1 more in same suit
static bool ckChuuren(int h[T]) {
  const int pat[] = {3,1,1,1,1,1,1,1,3};
  for (int s = 0; s < 3; s++) {
    bool ok = true; int extra = 0;
    for (int n = 0; n < 9; n++) {
      if (h[s*9+n] < pat[n]) { ok = false; break; }
      extra += h[s*9+n] - pat[n];
    }
    if (!ok) continue;
    int other = 0;
    for (int i = 0; i < T; i++)
      if (i < s*9 || i > s*9+8) other += h[i];
    if (other == 0 && extra == 1) return true;
  }
  return false;
}

// Chiitoitsu: 7 pairs
static bool ckChiitoitsu(int h[T]) {
  int pairs = 0;
  for (int i = 0; i < T; i++) {
    if (h[i] == 2) pairs++;
    else if (h[i] != 0) return false;
  }
  return pairs == 7;
}

// === Basic Points from Han/Fu ===
static int basicPoints(int han, int fu) {
  if (han >= 26) return 16000; // double yakuman
  if (han >= 13) return 8000;
  if (han >= 11) return 6000;
  if (han >= 8)  return 4000;
  if (han >= 6)  return 3000;
  if (han >= 5)  return 2000;
  int bp = fu * (1 << (han + 2));
  return bp >= 2000 ? 2000 : bp;
}

static const char* limitLabel(int han, int fu) {
  return mjLimitName(han, fu);
}

// === Fill Payment ===
static void fillPayment(Result& r, int bp, const GameCond& gc) {
  r.dealerRon     = ru100(bp * 6) + gc.honba * 300;
  r.dealerTsumoAll = ru100(bp * 2) + gc.honba * 100;
  r.ndRon         = ru100(bp * 4) + gc.honba * 300;
  r.ndTsumoS      = ru100(bp)     + gc.honba * 100;
  r.ndTsumoD      = ru100(bp * 2) + gc.honba * 100;
}

// === Add a yaku to result ===
static void addYaku(Result& r, const char* name, int han) {
  if (r.yakuN >= 20) return;
  strncpy(r.yaku[r.yakuN].name, name, 31);
  r.yaku[r.yakuN].name[31] = 0;
  r.yaku[r.yakuN].han = han;
  r.yakuN++;
}

// === Main Score Calculation ===

static void calculate(int hand[T], int win, const GameCond& gc, Result& r) {
  memset(&r, 0, sizeof(r));
  r.ok = false;

  int total = 0;
  for (int i = 0; i < T; i++) total += hand[i];
  if (total != 14) return;

  int bestScore = -1;
  Result bestR;
  memset(&bestR, 0, sizeof(bestR));
  bool canWin = false;  // any valid shape found (even without yaku)

  // --- Yakuman hand-level checks ---

  // Kokushi
  if (ckKokushi(hand)) {
    canWin = true;
    Result yr; memset(&yr, 0, sizeof(yr));
    yr.ok = true; yr.han = 13; yr.fu = 0;
    yr.limitName = mjS(MjStr::Yakuman);
    addYaku(yr, mjS(MjStr::YakuKokushi), 13);
    int bp = 8000;
    fillPayment(yr, bp, gc);
    int sc = gc.seatWind == 27 ? ru100(bp*6) : ru100(bp*4);
    if (sc > bestScore) { bestScore = sc; bestR = yr; }
  }

  if (ckTsuuiisou(hand)) {
    Result yr; memset(&yr, 0, sizeof(yr));
    yr.ok = true; yr.han = 13; yr.fu = 0;
    yr.limitName = mjS(MjStr::Yakuman);
    addYaku(yr, mjS(MjStr::YakuTsuuiisou), 13);
    fillPayment(yr, 8000, gc);
    int sc = gc.seatWind == 27 ? ru100(8000*6) : ru100(8000*4);
    if (sc > bestScore) { bestScore = sc; bestR = yr; }
  }

  if (ckChinroutou(hand)) {
    Result yr; memset(&yr, 0, sizeof(yr));
    yr.ok = true; yr.han = 13; yr.fu = 0;
    yr.limitName = mjS(MjStr::Yakuman);
    addYaku(yr, mjS(MjStr::YakuChinroutou), 13);
    fillPayment(yr, 8000, gc);
    int sc = gc.seatWind == 27 ? ru100(8000*6) : ru100(8000*4);
    if (sc > bestScore) { bestScore = sc; bestR = yr; }
  }

  if (ckRyuuiisou(hand)) {
    Result yr; memset(&yr, 0, sizeof(yr));
    yr.ok = true; yr.han = 13; yr.fu = 0;
    yr.limitName = mjS(MjStr::Yakuman);
    addYaku(yr, mjS(MjStr::YakuRyuuiisou), 13);
    fillPayment(yr, 8000, gc);
    int sc = gc.seatWind == 27 ? ru100(8000*6) : ru100(8000*4);
    if (sc > bestScore) { bestScore = sc; bestR = yr; }
  }

  if (ckChuuren(hand)) {
    Result yr; memset(&yr, 0, sizeof(yr));
    yr.ok = true; yr.han = 13; yr.fu = 0;
    yr.limitName = mjS(MjStr::Yakuman);
    addYaku(yr, mjS(MjStr::YakuChuuren), 13);
    fillPayment(yr, 8000, gc);
    int sc = gc.seatWind == 27 ? ru100(8000*6) : ru100(8000*4);
    if (sc > bestScore) { bestScore = sc; bestR = yr; }
  }

  // --- Yakuman: Tenhou / Chiihou / Renhou ---
  if (gc.tenhou && gc.seatWind == 27) {
    Result yr; memset(&yr, 0, sizeof(yr));
    yr.ok = true; yr.han = 13; yr.fu = 0;
    yr.limitName = mjS(MjStr::Yakuman);
    addYaku(yr, mjS(MjStr::YakuTenhou), 13);
    fillPayment(yr, 8000, gc);
    int sc = ru100(8000*6);
    if (sc > bestScore) { bestScore = sc; bestR = yr; }
  }
  if (gc.chiihou && gc.seatWind != 27) {
    Result yr; memset(&yr, 0, sizeof(yr));
    yr.ok = true; yr.han = 13; yr.fu = 0;
    yr.limitName = mjS(MjStr::Yakuman);
    addYaku(yr, mjS(MjStr::YakuChiihou), 13);
    fillPayment(yr, 8000, gc);
    int sc = ru100(8000*4);
    if (sc > bestScore) { bestScore = sc; bestR = yr; }
  }
  if (gc.renhou) {
    Result yr; memset(&yr, 0, sizeof(yr));
    yr.ok = true; yr.han = 13; yr.fu = 0;
    yr.limitName = mjS(MjStr::Yakuman);
    addYaku(yr, mjS(MjStr::YakuRenhou), 13);
    fillPayment(yr, 8000, gc);
    int sc = gc.seatWind == 27 ? ru100(8000*6) : ru100(8000*4);
    if (sc > bestScore) { bestScore = sc; bestR = yr; }
  }

  // --- Chiitoitsu (seven pairs) ---
  if (ckChiitoitsu(hand)) {
    canWin = true;
    Result yr; memset(&yr, 0, sizeof(yr));
    yr.ok = true; yr.fu = 25;
    int han = 2;
    addYaku(yr, mjS(MjStr::YakuChiitoitsu), 2);

    if (ckTanyao(hand))   { addYaku(yr, mjS(MjStr::YakuTanyao), 1);  han += 1; }
    if (ckHonitsu(hand))  { addYaku(yr, mjS(MjStr::YakuHonitsu), 3);  han += 3; }
    if (ckChinitsu(hand)) { addYaku(yr, mjS(MjStr::YakuChinitsu), 6);  han += 6; }
    if (ckHonroutou(hand)){ addYaku(yr, mjS(MjStr::YakuHonroutou), 2);  han += 2; }
    if (gc.doubleRiichi)  { addYaku(yr, mjS(MjStr::YakuDoubleRiichi), 2);   han += 2; }
    else if (gc.riichi)   { addYaku(yr, mjS(MjStr::YakuRiichi), 1);    han += 1; }
    if (gc.ippatsu)       { addYaku(yr, mjS(MjStr::YakuIppatsu), 1);    han += 1; }
    if (gc.tsumo)         { addYaku(yr, mjS(MjStr::YakuMenzeTsumo), 1); han += 1; }
    if (gc.dora > 0)      { addYaku(yr, mjS(MjStr::YakuDora), gc.dora); han += gc.dora; }
    if (gc.rinshan)       { addYaku(yr, mjS(MjStr::YakuRinshan), 1); han += 1; }
    if (gc.haitei)        { addYaku(yr, mjS(MjStr::YakuHaitei), 1); han += 1; }
    if (gc.houtei)        { addYaku(yr, mjS(MjStr::YakuHoutei), 1); han += 1; }
    if (gc.chankan)       { addYaku(yr, mjS(MjStr::YakuChankan), 1);    han += 1; }

    yr.han = han;
    int bp = basicPoints(han, 25);
    yr.limitName = limitLabel(han, 25);
    fillPayment(yr, bp, gc);
    int sc = gc.seatWind == 27 ? (gc.tsumo ? ru100(bp*2)*3 : ru100(bp*6))
                               : (gc.tsumo ? ru100(bp)*2 + ru100(bp*2) : ru100(bp*4));
    if (sc > bestScore) { bestScore = sc; bestR = yr; }
  }

  // --- Normal decomposition ---
  int nd = decompose(hand);
  for (int di = 0; di < nd; di++) {
    const Decomp& d = s_dec[di];

    // Validate: each called meld must appear in the decomposition.
    // Without this check, tiles locked in called melds (e.g. a kan)
    // can be rearranged into different formations (pair + sequence),
    // producing false positives.
    if (gc.calledN > 0) {
      bool validDecomp = true;
      bool used[4] = {};
      for (int ci = 0; ci < gc.calledN; ci++) {
        bool found = false;
        for (int mi = 0; mi < 4; mi++) {
          if (used[mi]) continue;
          if ((int)d.m[mi].type == gc.calledMeldType[ci] &&
              d.m[mi].tile == gc.calledMeldTile[ci]) {
            used[mi] = true;
            found = true;
            break;
          }
        }
        if (!found) { validDecomp = false; break; }
      }
      if (!validDecomp) continue;
    }

    canWin = true;  // valid decomposition exists
    Result yr; memset(&yr, 0, sizeof(yr));
    yr.ok = true;
    int han = 0;
    bool yakuman = false;

    // Decomposition-dependent yakuman
    if (ckDaisangen(d)) {
      addYaku(yr, mjS(MjStr::YakuDaisangen), 13);
      han = 13; yakuman = true;
    }
    if (countAnko(d, win, gc.tsumo, gc) == 4) {
      // Check for tanki wait (四暗刻単騎 = double yakuman)
      WT swt = detectWait(d, win);
      if (swt == TANKI) {
        addYaku(yr, mjS(MjStr::YakuSuuankouTanki), 26);
        han = 26; yakuman = true;
      } else {
        addYaku(yr, mjS(MjStr::YakuSuuankou), 13);
        han = 13; yakuman = true;
      }
    }
    if (ckDaisuushii(d)) {
      addYaku(yr, mjS(MjStr::YakuDaisuushii), 13);
      han = 13; yakuman = true;
    }
    if (ckShousuushii(d)) {
      addYaku(yr, mjS(MjStr::YakuShousuushii), 13);
      han = 13; yakuman = true;
    }
    // Suukantsu (four quads) - yakuman
    if (gc.kanCount == 4) {
      addYaku(yr, mjS(MjStr::YakuSuukantsu), 13);
      han = 13; yakuman = true;
    }

    if (!yakuman) {
      bool menzen = (gc.openMeldCount == 0);

      // Pinfu (menzen only)
      WT wt = detectWait(d, win);
      bool pinfu = false;
      if (menzen && allSeq(d) && wt == RYANMEN &&
          !isDragon(d.pair) && d.pair != gc.roundWind && d.pair != gc.seatWind) {
        addYaku(yr, mjS(MjStr::YakuPinfu), 1); han++; pinfu = true;
      }

      // Tanyao
      if (ckTanyao(hand)) { addYaku(yr, mjS(MjStr::YakuTanyao), 1); han++; }

      // Yakuhai
      for (int i = 0; i < 4; i++) {
        if (d.m[i].type != TRI) continue;
        int t = d.m[i].tile;
        if (t == 31) { addYaku(yr, mjS(MjStr::YakuHakuYakuhai), 1); han++; }
        if (t == 32) { addYaku(yr, mjS(MjStr::YakuHatsuYakuhai), 1); han++; }
        if (t == 33) { addYaku(yr, mjS(MjStr::YakuChunYakuhai), 1); han++; }
        if (t == gc.roundWind) { addYaku(yr, mjS(MjStr::YakuRoundWindYH), 1); han++; }
        if (t == gc.seatWind && (t != gc.roundWind || gc.seatWind != gc.roundWind)) {
          addYaku(yr, mjS(MjStr::YakuSeatWindYH), 1); han++;
        } else if (t == gc.seatWind && t == gc.roundWind) {
          addYaku(yr, mjS(MjStr::YakuSeatWindYH), 1); han++;
        }
      }

      // Ryanpeiko vs Iipeiko (menzen only)
      if (menzen) {
        if (ckRyanpeiko(d))     { addYaku(yr, mjS(MjStr::YakuRyanpeiko), 3); han += 3; }
        else if (ckIipeiko(d))  { addYaku(yr, mjS(MjStr::YakuIipeiko), 1); han++; }
      }

      // Toitoi
      if (allTri(d)) { addYaku(yr, mjS(MjStr::YakuToitoi), 2); han += 2; }

      // Sananko
      int ak = countAnko(d, win, gc.tsumo, gc);
      if (ak == 3) { addYaku(yr, mjS(MjStr::YakuSananko), 2); han += 2; }

      // Sankantsu (three quads)
      if (gc.kanCount == 3) { addYaku(yr, mjS(MjStr::YakuSankantsu), 2); han += 2; }

      // Some yaku lose 1 han when open (kuisagari)
      // Sanshoku doujun
      if (ckSanshoku(d)) { int h = menzen ? 2 : 1; addYaku(yr, mjS(MjStr::YakuSanshoku), h); han += h; }

      // Sanshoku doukou
      if (ckSanshokuDk(d)) { addYaku(yr, mjS(MjStr::YakuSanshokuDk), 2); han += 2; }

      // Ittsu
      if (ckIttsu(d)) { int h = menzen ? 2 : 1; addYaku(yr, mjS(MjStr::YakuIttsu), h); han += h; }

      // Honroutou (check first — supersedes chanta/junchan)
      bool honroutou = ckHonroutou(hand);
      if (honroutou) { addYaku(yr, mjS(MjStr::YakuHonroutou), 2); han += 2; }

      // Junchan / Chanta (kuisagari) — mutually exclusive with honroutou
      if (!honroutou) {
        if (ckJunchan(d))      { int h = menzen ? 3 : 2; addYaku(yr, mjS(MjStr::YakuJunchan), h); han += h; }
        else if (ckChanta(d))  { int h = menzen ? 2 : 1; addYaku(yr, mjS(MjStr::YakuChanta), h); han += h; }
      }

      // Shousangen
      if (ckShousangen(d)) { addYaku(yr, mjS(MjStr::YakuShousangen), 2); han += 2; }

      // Chinitsu / Honitsu (kuisagari)
      if (ckChinitsu(hand))      { int h = menzen ? 6 : 5; addYaku(yr, mjS(MjStr::YakuChinitsu), h); han += h; }
      else if (ckHonitsu(hand))  { int h = menzen ? 3 : 2; addYaku(yr, mjS(MjStr::YakuHonitsu), h); han += h; }

      // Menzen tsumo (menzen only)
      if (menzen && gc.tsumo) { addYaku(yr, mjS(MjStr::YakuMenzeTsumoR), 1); han++; }

      // Riichi / Double Riichi / Ippatsu
      if (gc.doubleRiichi)  { addYaku(yr, mjS(MjStr::YakuDoubleRiichi), 2); han += 2; }
      else if (gc.riichi)   { addYaku(yr, mjS(MjStr::YakuRiichi), 1); han++; }
      if (gc.ippatsu)       { addYaku(yr, mjS(MjStr::YakuIppatsu), 1); han++; }

      // Dora
      if (gc.dora > 0) { addYaku(yr, mjS(MjStr::YakuDora), gc.dora); han += gc.dora; }

      // Extra win conditions (1 han each)
      if (gc.rinshan) { addYaku(yr, mjS(MjStr::YakuRinshan), 1); han++; }
      if (gc.haitei)  { addYaku(yr, mjS(MjStr::YakuHaitei), 1); han++; }
      if (gc.houtei)  { addYaku(yr, mjS(MjStr::YakuHoutei), 1); han++; }
      if (gc.chankan) { addYaku(yr, mjS(MjStr::YakuChankan), 1); han++; }

      // No valid yaku? (dora alone doesn't count)
      int nonDoraHan = han - gc.dora;
      if (!gc.riichi && !gc.tsumo) {
        // Check if there's at least 1 real yaku (non-dora, non-riichi, non-tsumo)
        if (nonDoraHan <= 0) continue;
      } else if (nonDoraHan <= 0 && gc.dora > 0 && !gc.riichi && !gc.tsumo) {
        continue;
      }
      if (han == 0) continue;

      // Calculate fu
      int fu = calcFu(d, win, gc);
      if (pinfu && gc.tsumo) {
        fu = 20; // Special pinfu tsumo: exactly 20 fu
      } else if (fu < 30) {
        fu = 30; // Minimum 30 fu for all other hands (open nashi / kuipin)
      }

      yr.han = han;
      yr.fu = fu;
    } else {
      yr.han = han;
      yr.fu = 0;
    }

    int bp = basicPoints(yr.han, yr.fu);
    yr.limitName = limitLabel(yr.han, yr.fu);
    fillPayment(yr, bp, gc);

    int sc;
    if (gc.seatWind == 27) {
      sc = gc.tsumo ? ru100(bp*2)*3 : ru100(bp*6);
    } else {
      sc = gc.tsumo ? ru100(bp)*2 + ru100(bp*2) : ru100(bp*4);
    }
    if (sc > bestScore) { bestScore = sc; bestR = yr; }
  }

  if (bestScore > 0) {
    r = bestR;
    r.ok = true;
    r.canWin = true;
  } else if (canWin) {
    r.ok = false;
    r.canWin = true;  // valid shape but no yaku
  }
}

// === Tile Display Labels ===
inline const char* tileLabel(int t) {
  static const char* lbl[] = {
    "1m","2m","3m","4m","5m","6m","7m","8m","9m",
    "1p","2p","3p","4p","5p","6p","7p","8p","9p",
    "1s","2s","3s","4s","5s","6s","7s","8s","9s",
    "東","南","西","北","白","發","中"
  };
  return (t >= 0 && t < T) ? lbl[t] : "?";
}

inline const char* windLabel(int w) {
  if (w == 27) return "東";
  if (w == 28) return "南";
  if (w == 29) return "西";
  if (w == 30) return "北";
  return "?";
}

} // namespace mj
