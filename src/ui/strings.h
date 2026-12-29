// English and Arabic user interface text.
#pragma once

namespace ns {

enum class Lang : int { English = 0, Arabic = 1 };
void setLanguage(Lang l);
Lang language();
bool isRtl();

#define NS_STRINGS(X)                                                                                              \
    X(AppName, "QUANTUM WING", "كوانتم وينج")                                                                    \
    X(Tagline, "Fly with your body. Fire with your arms.", "حلّق بجسمك. أطلق بذراعيك.")                         \
    X(OnePlayer, "1 Player", "لاعب واحد")                                                                          \
    X(TwoPlayers, "2 Players", "لاعبان")                                                                            \
    X(OnePlayerDesc, "Clear the waves and break the carriers.", "اهزم الموجات وحطّم حاملات العدو.")             \
    X(TwoPlayersDesc, "Stand side by side. Each of you flies a ship, together.", "قفا جنباً إلى جنب. كل واحد يقود سفينة، معاً.") \
    X(HowToPlay, "How to play", "طريقة اللعب")                                                                     \
    X(Settings, "Settings", "الإعدادات")                                                                           \
    X(Back, "Back", "رجوع")                                                                                         \
    X(Resume, "Resume", "متابعة")                                                                                  \
    X(Restart, "Play again", "العب مجدداً")                                                                        \
    X(MainMenu, "Main menu", "القائمة الرئيسية")                                                                  \
    X(Paused, "Paused", "إيقاف مؤقت")                                                                             \
    X(Score, "Score", "النقاط")                                                                                    \
    X(Best, "Best", "الأفضل")                                                                                       \
    X(Team, "Team", "الفريق")                                                                                       \
    X(Wave, "Wave", "الموجة")                                                                                       \
    X(WaveFmt, "WAVE %d", "الموجة %d")                                                                              \
    X(CarrierWarn, "CARRIER INCOMING", "حاملة قادمة")                                                              \
    X(PopNova, "NOVA!", "نوفا!")                                                                                    \
    X(PopCarrierDown, "CARRIER DOWN!", "سقطت الحاملة!")                                                           \
    X(PopComboFmt, "%d HIT COMBO", "سلسلة %d إصابات")                                                              \
    X(GameOver, "Game over", "انتهت اللعبة")                                                                       \
    X(NewRecord, "New record!", "رقم قياسي جديد!")                                                                \
    X(Go, "GO!", "انطلق!")                                                                                          \
    X(Player1, "Player 1", "اللاعب 1")                                                                             \
    X(Player2, "Player 2", "اللاعب 2")                                                                             \
    X(ChooseShip, "Choose your ship", "اختر سفينتك")                                                              \
    X(Ready, "Ready", "جاهز")                                                                                       \
    X(Waiting, "Waiting...", "بانتظار...")                                                                         \
    X(ShipSaqr, "SAQR", "صقر")                                                                                      \
    X(ShipNoor, "NOOR", "نور")                                                                                      \
    X(ShipRaad, "RAAD", "رعد")                                                                                      \
    X(ClassSaqr, "Interceptor", "اعتراضية")                                                                        \
    X(ClassNoor, "Scout", "استطلاع")                                                                               \
    X(ClassRaad, "Gunship", "حربية ثقيلة")                                                                         \
    X(DescSaqr, "Balanced. Twin wing lasers.", "متوازنة. ليزر مزدوج على الجناحين.")                               \
    X(DescNoor, "Fastest. Light shield, quick Nova.", "الأسرع. درع خفيف ونوفا أسرع.")                             \
    X(DescRaad, "Slow and tough. Heavy shield, 6 missiles.", "بطيئة وقوية. درع ثقيل و6 صواريخ.")                 \
    X(StatSpeed, "Speed", "السرعة")                                                                                 \
    X(StatArmor, "Armor", "الدرع")                                                                                  \
    X(StatPower, "Firepower", "القوة")                                                                              \
    X(Calibrate, "Stand straight, arms down, whole body in view", "قف مستقيماً، ذراعاك للأسفل، وجسمك كاملاً في الصورة") \
    X(CalibrateTwo, "Both players: stand side by side, arms down", "اللاعبان: قفا جنباً إلى جنب، الذراعان للأسفل")  \
    X(CalibrateHold, "Hold still...", "اثبت قليلاً...")                                                            \
    X(CalibrateDone, "Ready!", "جاهز!")                                                                             \
    X(StepIntoView, "Step into view", "ادخل إلى الصورة")                                                           \
    X(MoveFly, "Fly", "الطيران")                                                                                    \
    X(MoveFlyDesc, "Lean or step left and right. Crouch to dive, stand tall to climb.", "مِل أو تحرك يميناً ويساراً. انحنِ للهبوط وقف مستقيماً للصعود.") \
    X(MoveBank, "Bank", "الانعطاف")                                                                                 \
    X(MoveBankDesc, "Arms out like wings, tilt them to turn hard.", "افرد ذراعيك كالجناحين ومِلهما للانعطاف بقوة.") \
    X(MoveBoost, "Boost", "التسارع")                                                                                \
    X(MoveBoostDesc, "Run in place. More speed, more points.", "اركض في مكانك. سرعة أكبر ونقاط أكثر.")             \
    X(MoveRoll, "Barrel roll", "الدوران")                                                                            \
    X(MoveRollDesc, "Hop quickly to one side to dodge fire.", "اقفز بسرعة إلى جانب لتتفادى النيران.")              \
    X(MoveLasers, "Lasers", "الليزر")                                                                               \
    X(MoveLasersDesc, "Punch forward with either hand. Keep a fist forward to keep firing.", "اضرب للأمام بأي يد. أبقِ قبضتك للأمام لتواصل الإطلاق.") \
    X(MoveSweep, "Ion sweep", "الشعاع الأيوني")                                                                    \
    X(MoveSweepDesc, "Swipe one arm across your body to cut a whole row.", "اسحب ذراعاً عبر جسمك لتقطع صفاً كاملاً.") \
    X(MoveMissiles, "Missiles", "الصواريخ")                                                                         \
    X(MoveMissilesDesc, "Push both fists forward together. Homing missiles.", "ادفع قبضتيك للأمام معاً. صواريخ موجّهة.") \
    X(MoveShield, "Shield", "الدرع")                                                                                \
    X(MoveShieldDesc, "Cross your forearms in front of your chest and hold.", "اعقد ساعديك أمام صدرك وثبّتهما.")     \
    X(MoveNova, "Nova", "نوفا")                                                                                     \
    X(MoveNovaDesc, "Both hands up high, then pull them down hard. Needs a full charge.", "ارفع يديك عالياً ثم اسحبهما للأسفل بقوة. تحتاج شحنة كاملة.") \
    X(Flight, "FLIGHT", "طيران")                                                                                    \
    X(Weapon, "WEAPON", "سلاح")                                                                                     \
    X(Shield, "Shield", "الدرع")                                                                                    \
    X(Hull, "Hull", "الهيكل")                                                                                        \
    X(NovaCharge, "Nova", "نوفا")                                                                                   \
    X(NovaReady, "NOVA READY: hands up, then down!", "نوفا جاهزة: ارفع يديك ثم اسحبهما!")                        \
    X(Lives, "Lives", "المحاولات")                                                                                 \
    X(Kills, "Destroyed", "تم تدميرها")                                                                            \
    X(Accuracy, "Accuracy", "الدقة")                                                                               \
    X(BestCombo, "Best combo", "أفضل سلسلة")                                                                       \
    X(WavesCleared, "Waves", "الموجات")                                                                            \
    X(Respawning, "Back in 2 seconds", "تعود خلال ثانيتين")                                                        \
    X(OutOfLives, "Out of ships", "نفدت السفن")                                                                    \
    X(TrackFast, "Fast", "سريع")                                                                                    \
    X(TrackAccurate, "Accurate", "دقيق")                                                                           \
    X(Tracking, "Body tracking", "تتبع الجسم")                                                                      \
    X(Graphics, "Graphics", "الرسوم")                                                                               \
    X(GfxAuto, "Auto", "تلقائي")                                                                                    \
    X(GfxHigh, "High", "عالية")                                                                                     \
    X(GfxLow, "Low", "منخفضة")                                                                                      \
    X(Sound, "Sound", "الصوت")                                                                                      \
    X(Music, "Music", "الموسيقى")                                                                                   \
    X(Vibration, "Vibration", "الاهتزاز")                                                                          \
    X(Language, "Language", "اللغة")                                                                                \
    X(LanguageName, "English", "العربية")                                                                          \
    X(On, "On", "تشغيل")                                                                                            \
    X(Off, "Off", "إيقاف")                                                                                          \
    X(CameraNeeded, "The game needs the camera to see you play. Tap to allow it.", "تحتاج اللعبة إلى الكاميرا لتراك وأنت تلعب. المس للسماح.") \
    X(CameraBlocked, "Camera access is off. Turn it on for Quantum Wing in the phone settings.", "الوصول إلى الكاميرا متوقف. فعّله لكوانتم وينج من إعدادات الهاتف.") \
    X(CameraNeededPc, "The game needs a webcam to see you play. Connect one, then click Play.", "تحتاج اللعبة إلى كاميرا ويب لتراك وأنت تلعب. وصّل كاميرا ثم اضغط العب.") \
    X(CameraBlockedPc, "The game can't open a webcam. Connect one, close other apps that use it, and check the camera privacy settings.", "لا تستطيع اللعبة فتح كاميرا الويب. وصّل كاميرا، وأغلق البرامج الأخرى التي تستخدمها، وتحقق من إعدادات خصوصية الكاميرا.") \
    X(CameraStarting, "Starting the camera...", "جارٍ تشغيل الكاميرا...")                                        \
    X(Play, "Play", "العب")                                                                                         \
    X(HoverHint, "Raise a hand and hold it over a button to press it. Swipe to change ship.", "ارفع يدك وثبّتها فوق الزر للضغط عليه. اسحب يدك لتغيير السفينة.") \
    X(HowGestures, "No touching needed: raise a hand to move the pointer and hold it on a button.", "بدون لمس: ارفع يدك لتحريك المؤشر وثبّتها على الزر.") \
    X(HoldToPause, "Keep both hands up to pause", "أبقِ يديك مرفوعتين للإيقاف المؤقت")                            \
    X(TapToContinue, "Tap or raise both hands to play again", "المس الشاشة أو ارفع يديك للعب مجدداً")              \
    X(About, "Made by Quantum Billing Company", "من تطوير شركة كوانتم بيلنج")                                      \
    X(PhoneTip, "Put the phone on a table or stand, about 2 metres away", "ضع الهاتف على طاولة أو حامل على بعد مترين تقريباً") \
    X(PcTip, "Stand about 2 metres from the webcam, so it sees you from head to feet", "قف على بعد مترين تقريباً من الكاميرا حتى تراك من الرأس إلى القدمين") \
    X(KeysTip, "Keyboard: arrows fly, Space lasers, X missiles, Z sweep, C shield, V nova, B boost", "لوحة المفاتيح: الأسهم للطيران، المسافة لليزر، X صواريخ، Z شعاع، C درع، V نوفا، B تسارع") \
    X(Tracked, "Tracking you", "أتتبعك")                                                                            \
    X(NotTracked, "Can't see you", "لا أراك")                                                                       \
    X(Locks, "LOCK", "قفل")

enum class S : int {
#define NS_ENUM(id, en, ar) id,
    NS_STRINGS(NS_ENUM)
#undef NS_ENUM
    Count
};

const char* tr(S id);

}  // namespace ns
