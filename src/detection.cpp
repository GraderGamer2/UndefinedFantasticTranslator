#include "detection.hpp"
#include "quality.hpp"
#include <glib.h>
#include <cstdio>
#ifdef UFT_HAVE_CLD2
#include <cld2/public/compact_lang_det.h>
#endif
namespace uft {
Detection detect_language(std::string_view text) {
    if(text.empty()||text.size()>128*1024||!quality::valid_utf8(text))
        return {{},"Language detection requires valid UTF-8 text (up to 128 KiB)."};
#ifndef UFT_HAVE_CLD2
    return {{},"Automatic language detection is unavailable in this build. Select the source language."};
#else
    // CLD2 can default to English on very short inputs. Count actual letters,
    // not bytes or punctuation, before asking it to classify anything.
    unsigned letters=0;
    for(const char* p=text.data(),*end=p+text.size();p<end;p=g_utf8_next_char(p))
        if(g_unichar_isalpha(g_utf8_get_char(p)))++letters;
    if(letters<20)return {{},"Text is too short for reliable automatic detection. Select the source language."};
    CLD2::Language langs[3]{};
    int percentages[3]{},text_bytes=0;
    bool reliable=false;
    const auto lang=CLD2::DetectLanguageSummary(text.data(),static_cast<int>(text.size()),true,
        langs,percentages,&text_bytes,&reliable);
    // These are conservative acceptance thresholds, not calibrated accuracy
    // or probabilities. The percentages are approximate text coverage.
    if(!reliable||lang!=langs[0]||percentages[0]<90||percentages[1]>10||text_bytes<20)
        return {{},"Source language is uncertain or mixed. Select it explicitly."};
    switch(lang){
        case CLD2::ENGLISH:return {"en",{}};
        case CLD2::INDONESIAN:return {"id",{}};
        case CLD2::JAPANESE:return {"ja",{}};
        case CLD2::GERMAN:return {"de",{}};
        case CLD2::CHINESE:return {"zh-Hans",{}};
        case CLD2::KOREAN:return {"ko",{}};
        case CLD2::ARABIC:return {"ar",{}};
        case CLD2::FRENCH:return {"fr",{}};
        case CLD2::SPANISH:return {"es",{}};
        case CLD2::NORWEGIAN:
        case CLD2::NORWEGIAN_N:
            return {{},"Norwegian variety is ambiguous. Select Bokmal or Nynorsk explicitly."};
        default:return {{},"Detected language is not in the approved automatic source-language list. Select a supported source explicitly."};
    }
#endif
}
}
