#include "evaluation.hpp"
#include <cmath>
#include <stdexcept>
using uft::evaluation::Chrf;
int main(){
    auto check=[](bool x){if(!x)throw std::runtime_error("chrF regression");};
    Chrf identical;identical.add("日本 語", "日本語");check(std::abs(identical.score()-100)<1e-10);
    Chrf disjoint;disjoint.add("abc", "xyz");check(disjoint.score()==0);
    Chrf partial;partial.add("ab", "abc");check(std::abs(partial.score()-63.63636363636363)<1e-9);
    Chrf corpus;corpus.add("a","b");corpus.add("b","a");check(corpus.score()==0&&corpus.segments()==2);
    Chrf short_ref;short_ref.add("abc","a");short_ref.add("ab","ab");check(std::abs(short_ref.score()-95.23809523809524)<1e-9);
    Chrf repetition;repetition.add("aaa","a");check(std::abs(repetition.score()-71.42857142857143)<1e-9);
    Chrf empty;empty.add("","reference");check(empty.score()==0&&empty.segments()==1);
    Chrf invalid;bool caught=false;try{invalid.add("\xc0\xaf","test");}catch(const std::invalid_argument&){caught=true;}check(caught&&invalid.segments()==0);
    caught=false;try{invalid.add("text"," \t");}catch(const std::invalid_argument&){caught=true;}check(caught);
    Chrf ws;ws.add("a\xc2\xa0" "b\xe3\x80\x80" "c","abc");check(std::abs(ws.score()-100)<1e-10);
}
