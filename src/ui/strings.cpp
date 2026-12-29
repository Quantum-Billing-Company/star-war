#include "strings.h"

namespace ns {

static Lang gLang = Lang::English;

void setLanguage(Lang l) { gLang = l; }
Lang language() { return gLang; }
bool isRtl() { return gLang == Lang::Arabic; }

static const char* kEn[] = {
#define NS_EN(id, en, ar) en,
    NS_STRINGS(NS_EN)
#undef NS_EN
};
static const char* kAr[] = {
#define NS_AR(id, en, ar) ar,
    NS_STRINGS(NS_AR)
#undef NS_AR
};

const char* tr(S id) {
    int i = int(id);
    if (i < 0 || i >= int(S::Count)) return "";
    return gLang == Lang::Arabic ? kAr[i] : kEn[i];
}

}  // namespace ns
