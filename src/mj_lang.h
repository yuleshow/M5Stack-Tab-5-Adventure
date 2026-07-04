// mj_lang.h - Mahjong Calculator i18n (Chinese / Japanese / English)
#pragma once

enum class MjLang : uint8_t { ZH = 0, JA = 1, EN = 2, COUNT = 3 };

extern MjLang g_mjLang;

// ---- String ID enum ----
enum class MjStr : uint8_t {
  // Picker UI
  Title,            // 麻將計算器 - 選牌
  ResultTitle,      // 計算結果
  BtnClear,         // 清除
  BtnCalc,          // 計算
  ClickBack,        // 點擊返回
  NoYaku,           // 無役
  CannotWin,        // 和了不能
  HandInsuf,        // 手牌不足
  SelectWinTile,    // 請先選擇和了牌

  // Condition labels
  RoundWind,        // 場風
  SeatWind,         // 自風
  Riichi,           // 立直
  WinMethod,        // 和牌
  Honba,            // 本場
  DoraLabel,        // 寶牌

  // Wind labels
  East,             // 東
  South,            // 南
  West,             // 西
  North,            // 北

  // Round wind values
  EastRound,        // 東場
  SouthRound,       // 南場

  // Seat wind values
  EastSeatDealer,   // 東家(莊)
  SouthSeat,        // 南家
  WestSeat,         // 西家
  NorthSeat,        // 北家

  // Tab labels
  TabHand,          // 手牌
  TabChi,           // 吃
  TabPon,           // 碰
  TabMinkan,        // 明槓
  TabAnkan,         // 暗槓
  TabWinTile,       // 和了牌
  TabDora,          // 寶牌指示牌

  // Section labels
  SecHand,          // 手牌
  SecWin,           // 和

  // Riichi names
  RiichiNone,       // 無
  RiichiNormal,     // 立直
  RiichiIppatsu,    // 立直一發
  RiichiDouble,     // 雙立直
  RiichiDoubleIpp,  // 雙立直一發

  // Win method names
  WinRon,           // 榮和
  WinTsumo,         // 自摸
  WinRinshan,       // 槓上開花
  WinHaitei,        // 海底撈月
  WinHoutei,        // 河底撈魚
  WinChankan,       // 槍槓
  WinTenhou,        // 天和
  WinChiihou,       // 地和
  WinRenhou,        // 人和

  // Result page
  FuUnit,           // 符
  HanUnit,          // 翻
  TotalLabel,       // 合計
  DealerPay,        // 閑
  NonDealerPay,     // 荘
  PointUnit,        // 點

  // Language switch
  LangLabel,        // 語言 / 言語 / Lang

  // Limit names
  Mangan,           // 滿貫
  Haneman,          // 跳滿
  Baiman,           // 倍滿
  Sanbaiman,        // 三倍滿
  Yakuman,          // 役滿
  DoubleYakuman,    // 雙倍役滿

  // Yaku names
  YakuKokushi,      // 國士無雙
  YakuTsuuiisou,    // 字一色
  YakuChinroutou,   // 清老頭
  YakuRyuuiisou,    // 綠一色
  YakuChuuren,      // 九蓮寶燈
  YakuTenhou,       // 天和
  YakuChiihou,      // 地和
  YakuRenhou,       // 人和
  YakuChiitoitsu,   // 七對子
  YakuTanyao,       // 斷幺九
  YakuHonitsu,      // 混一色
  YakuChinitsu,     // 清一色
  YakuHonroutou,    // 混老頭
  YakuDoubleRiichi, // 雙立直
  YakuRiichi,       // 立直
  YakuIppatsu,      // 一發
  YakuMenzeTsumo,   // 門前清自摸和
  YakuDora,         // 寶牌
  YakuRinshan,      // 槓上開花
  YakuHaitei,       // 海底撈月
  YakuHoutei,       // 河底撈魚
  YakuChankan,      // 槍槓
  YakuDaisangen,    // 大三元
  YakuSuuankouTanki,// 四暗刻單騎
  YakuSuuankou,     // 四暗刻
  YakuDaisuushii,   // 大四喜
  YakuShousuushii,  // 小四喜
  YakuSuukantsu,    // 四槓子
  YakuPinfu,        // 平和
  YakuHakuYakuhai,  // 橫著走(白)
  YakuHatsuYakuhai, // 橫著走(發)
  YakuChunYakuhai,  // 橫著走(中)
  YakuRoundWindYH,  // 橫著走(場風)
  YakuSeatWindYH,   // 橫著走(自風)
  YakuRyanpeiko,    // 二般高(二杯口)
  YakuIipeiko,      // 一般高(一杯口)
  YakuToitoi,       // 對對和
  YakuSananko,      // 三暗刻
  YakuSankantsu,    // 三槓子
  YakuSanshoku,     // 三色同順
  YakuSanshokuDk,   // 三色同刻
  YakuIttsu,        // 一條龍(一氣通貫)
  YakuJunchan,      // 全幺九(純全帶)
  YakuChanta,       // 混全幺九(混全帶)
  YakuShousangen,   // 小三元
  YakuMenzeTsumoR,  // 門前清自摸和 (in normal decomp)

  _COUNT
};

// ---- String table ----
// Usage: mjS(MjStr::Title)

inline const char* mjS(MjStr id) {
  static const char* const table[(int)MjStr::_COUNT][(int)MjLang::COUNT] = {
    // Picker UI
    /* Title         */ { "麻將計算器 - 選牌", "麻雀計算機 - 牌選択", "Mahjong Calc - Select" },
    /* ResultTitle   */ { "計算結果", "計算結果", "Result" },
    /* BtnClear      */ { "清除", "クリア", "Clear" },
    /* BtnCalc       */ { "計算", "計算", "Calc" },
    /* ClickBack     */ { "點擊返回", "タップで戻る", "Tap to go back" },
    /* NoYaku        */ { "無役", "役なし", "No Yaku" },
    /* CannotWin     */ { "和了不能", "和了不可", "Cannot Win" },
    /* HandInsuf     */ { "手牌不足", "手牌不足", "Not enough tiles" },
    /* SelectWinTile */ { "請先選擇和了牌", "和了牌を選択してください", "Select win tile first" },

    // Condition labels
    /* RoundWind     */ { "場風", "場風", "Round" },
    /* SeatWind      */ { "自風", "自風", "Seat" },
    /* Riichi        */ { "立直", "立直", "Riichi" },
    /* WinMethod     */ { "和牌", "和了", "Win" },
    /* Honba         */ { "本場", "本場", "Honba" },
    /* DoraLabel     */ { "寶牌", "ドラ", "Dora" },

    // Wind labels
    /* East          */ { "東", "東", "E" },
    /* South         */ { "南", "南", "S" },
    /* West          */ { "西", "西", "W" },
    /* North         */ { "北", "北", "N" },

    // Round wind values
    /* EastRound     */ { "東場", "東場", "East" },
    /* SouthRound    */ { "南場", "南場", "South" },

    // Seat wind values
    /* EastSeatDealer*/ { "東家(莊)", "東家(親)", "East(Dlr)" },
    /* SouthSeat     */ { "南家", "南家", "South" },
    /* WestSeat      */ { "西家", "西家", "West" },
    /* NorthSeat     */ { "北家", "北家", "North" },

    // Tab labels
    /* TabHand       */ { "手牌", "手牌", "Hand" },
    /* TabChi        */ { "吃", "チー", "Chi" },
    /* TabPon        */ { "碰", "ポン", "Pon" },
    /* TabMinkan     */ { "明槓", "明槓", "Open Kan" },
    /* TabAnkan      */ { "暗槓", "暗槓", "Closed Kan" },
    /* TabWinTile    */ { "和了牌", "和了牌", "Win Tile" },
    /* TabDora       */ { "寶牌指示牌", "ドラ表示牌", "Dora Indicator" },

    // Section labels
    /* SecHand       */ { "手牌", "手牌", "Hand" },
    /* SecWin        */ { "和", "和", "Win" },

    // Riichi names
    /* RiichiNone    */ { "無", "なし", "None" },
    /* RiichiNormal  */ { "立直", "立直", "Riichi" },
    /* RiichiIppatsu */ { "立直一發", "立直一発", "Riichi+Ippatsu" },
    /* RiichiDouble  */ { "雙立直", "ダブル立直", "Double Riichi" },
    /* RiichiDoubleI */ { "雙立直一發", "ダブル立直一発", "Dbl Riichi+Ipp" },

    // Win method names
    /* WinRon        */ { "榮和", "ロン", "Ron" },
    /* WinTsumo      */ { "自摸", "ツモ", "Tsumo" },
    /* WinRinshan    */ { "槓上開花", "嶺上開花", "Rinshan" },
    /* WinHaitei     */ { "海底撈月", "海底撈月", "Haitei" },
    /* WinHoutei     */ { "河底撈魚", "河底撈魚", "Houtei" },
    /* WinChankan    */ { "槍槓", "槍槓", "Chankan" },
    /* WinTenhou     */ { "天和", "天和", "Tenhou" },
    /* WinChiihou    */ { "地和", "地和", "Chiihou" },
    /* WinRenhou     */ { "人和", "人和", "Renhou" },

    // Result page
    /* FuUnit        */ { "符", "符", "fu" },
    /* HanUnit       */ { "翻", "翻", "han" },
    /* TotalLabel    */ { "合計", "合計", "Total" },
    /* DealerPay     */ { "閑", "子", "Each " },
    /* NonDealerPay  */ { "莊", "親", "Dlr " },
    /* PointUnit     */ { "點", "点", "pts" },

    // Language switch
    /* LangLabel     */ { "語言", "言語", "Lang" },

    // Limit names
    /* Mangan        */ { "滿貫", "満貫", "Mangan" },
    /* Haneman       */ { "跳滿", "跳満", "Haneman" },
    /* Baiman        */ { "倍滿", "倍満", "Baiman" },
    /* Sanbaiman     */ { "三倍滿", "三倍満", "Sanbaiman" },
    /* Yakuman       */ { "役滿", "役満", "Yakuman" },
    /* DoubleYakuman */ { "雙倍役滿", "ダブル役満", "Double Yakuman" },

    // Yaku names
    /* YakuKokushi      */ { "國士無雙", "国士無双", "Thirteen Orphans" },
    /* YakuTsuuiisou    */ { "字一色", "字一色", "All Honors" },
    /* YakuChinroutou   */ { "清老頭", "清老頭", "All Terminals" },
    /* YakuRyuuiisou    */ { "綠一色", "緑一色", "All Green" },
    /* YakuChuuren      */ { "九蓮寶燈", "九蓮宝燈", "Nine Gates" },
    /* YakuTenhou       */ { "天和", "天和", "Heavenly Hand" },
    /* YakuChiihou      */ { "地和", "地和", "Earthly Hand" },
    /* YakuRenhou       */ { "人和", "人和", "Hand of Man" },
    /* YakuChiitoitsu   */ { "七對子", "七対子", "Seven Pairs" },
    /* YakuTanyao       */ { "斷幺九", "断ヤオ九", "All Simples" },
    /* YakuHonitsu      */ { "混一色", "混一色", "Half Flush" },
    /* YakuChinitsu     */ { "清一色", "清一色", "Full Flush" },
    /* YakuHonroutou    */ { "混老頭", "混老頭", "All Terminals & Honors" },
    /* YakuDoubleRiichi */ { "雙立直", "ダブル立直", "Double Riichi" },
    /* YakuRiichi       */ { "立直", "立直", "Riichi" },
    /* YakuIppatsu      */ { "一發", "一発", "Ippatsu" },
    /* YakuMenzeTsumo   */ { "門前清自摸和", "門前清自摸和", "Menzen Tsumo" },
    /* YakuDora         */ { "寶牌", "ドラ", "Dora" },
    /* YakuRinshan      */ { "槓上開花", "嶺上開花", "Rinshan Kaihou" },
    /* YakuHaitei       */ { "海底撈月", "海底摸月", "Last Tile Draw" },
    /* YakuHoutei       */ { "河底撈魚", "河底撈魚", "Last Tile Discard" },
    /* YakuChankan      */ { "槍槓", "槍槓", "Robbing a Kan" },
    /* YakuDaisangen    */ { "大三元", "大三元", "Big Three Dragons" },
    /* YakuSuuankouTanki*/ { "四暗刻單騎", "四暗刻単騎", "4 Concealed Triplets Wait" },
    /* YakuSuuankou     */ { "四暗刻", "四暗刻", "4 Concealed Triplets" },
    /* YakuDaisuushii   */ { "大四喜", "大四喜", "Big Four Winds" },
    /* YakuShousuushii  */ { "小四喜", "小四喜", "Little Four Winds" },
    /* YakuSuukantsu    */ { "四槓子", "四槓子", "Four Kans" },
    /* YakuPinfu        */ { "平和", "平和", "Pinfu" },
    /* YakuHakuYakuhai  */ { "役牌(白)", "役牌(白)", "Yakuhai (Haku)" },
    /* YakuHatsuYakuhai */ { "役牌(發)", "役牌(発)", "Yakuhai (Hatsu)" },
    /* YakuChunYakuhai  */ { "役牌(中)", "役牌(中)", "Yakuhai (Chun)" },
    /* YakuRoundWindYH  */ { "役牌(圈風)", "役牌(場風)", "Yakuhai (Round Wind)" },
    /* YakuSeatWindYH   */ { "役牌(座風)", "役牌(自風)", "Yakuhai (Seat Wind)" },
    /* YakuRyanpeiko    */ { "二般高(二杯口)", "二盃口", "Twice Double Seq" },
    /* YakuIipeiko      */ { "一般高(一杯口)", "一盃口", "Double Sequence" },
    /* YakuToitoi       */ { "對對和", "対々和", "All Triplets" },
    /* YakuSananko      */ { "三暗刻", "三暗刻", "3 Concealed Triplets" },
    /* YakuSankantsu    */ { "三槓子", "三槓子", "Three Kans" },
    /* YakuSanshoku     */ { "三色同順", "三色同順", "Mixed Triple Seq" },
    /* YakuSanshokuDk   */ { "三色同刻", "三色同刻", "Triple Triplets" },
    /* YakuIttsu        */ { "一條龍", "一気通貫", "Straight" },
    /* YakuJunchan      */ { "全幺九", "純全帯么九", "Terminals in Sets" },
    /* YakuChanta       */ { "混全幺九", "混全帯么九", "Mixed Outside Hand" },
    /* YakuShousangen   */ { "小三元", "小三元", "Little Three Dragons" },
    /* YakuMenzeTsumoR  */ { "門前清自摸和", "門前清自摸和", "Menzen Tsumo" },
  };
  return table[(int)id][(int)g_mjLang];
}

// Helper: get riichi name by index
inline const char* mjRiichiName(int idx) {
  const MjStr ids[] = {
    MjStr::RiichiNone, MjStr::RiichiNormal, MjStr::RiichiIppatsu,
    MjStr::RiichiDouble, MjStr::RiichiDoubleIpp
  };
  if (idx < 0 || idx >= 5) return "";
  return mjS(ids[idx]);
}

// Helper: get win method name by index
inline const char* mjWinMethodName(int idx) {
  const MjStr ids[] = {
    MjStr::WinRon, MjStr::WinTsumo, MjStr::WinRinshan, MjStr::WinHaitei,
    MjStr::WinHoutei, MjStr::WinChankan, MjStr::WinTenhou, MjStr::WinChiihou,
    MjStr::WinRenhou
  };
  if (idx < 0 || idx >= 9) return "";
  return mjS(ids[idx]);
}

// Helper: get seat wind label by index (27=East,...30=North)
inline const char* mjSeatWindName(int wind) {
  const MjStr ids[] = {
    MjStr::EastSeatDealer, MjStr::SouthSeat, MjStr::WestSeat, MjStr::NorthSeat
  };
  int i = wind - 27;
  if (i < 0 || i >= 4) return "";
  return mjS(ids[i]);
}

// Helper: get round wind label
inline const char* mjRoundWindName(int wind) {
  return (wind == 27) ? mjS(MjStr::EastRound) : mjS(MjStr::SouthRound);
}

// Helper: get limit name from han/fu
inline const char* mjLimitName(int han, int fu) {
  if (han >= 26) return mjS(MjStr::DoubleYakuman);
  if (han >= 13) return mjS(MjStr::Yakuman);
  if (han >= 11) return mjS(MjStr::Sanbaiman);
  if (han >= 8)  return mjS(MjStr::Baiman);
  if (han >= 6)  return mjS(MjStr::Haneman);
  if (han >= 5)  return mjS(MjStr::Mangan);
  if (fu * (1 << (han + 2)) >= 2000) return mjS(MjStr::Mangan);
  return nullptr;
}
