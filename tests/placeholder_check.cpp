#include "placeholder_check.hpp"
#include <stdexcept>
using uft::placeholder_check::extract;
int main(){
    auto check=[](bool v){if(!v)throw std::runtime_error("Placeholder regression");};
    auto equal=[](std::string_view a,std::string_view b){return extract(a)==extract(b);};
    check(equal("{name} %s","%s {name}"));
    check(equal("{0} {1}","{1} {0}"));
    check(!equal("{0} {1}","{0} {0}"));
    check(equal("%2$s %1$d","%1$d %2$s"));
    check(!equal("%2$s %1$d","%1$s %2$d"));
    check(!equal("%08d","%8d"));
    check(!equal("%.2f","%.3f"));
    check(!equal("%lld","%d"));
    check(!equal("%*.*f %s","%s %*.*f"));
    check(equal("%3$*1$.*2$f {name}","{name} %3$*1$.*2$f"));
    check(!equal("%3$*1$.*2$f","%3$*2$.*1$f"));
    check(!equal("{price:.2f}","{price:.3f}"));
    check(equal("{price:.2f} $" "{name} {{user}}","{{user}} {price:.2f} $" "{name}"));
    check(!equal("$" "{name}","{name}"));
    check(extract("{{name}").named.empty());
    check(extract("%not a format").positional.empty());
    check(extract("100%%").positional.empty());
    check(extract("100% complete").positional.empty());
    check(extract("%1$*d").named.empty());
    check(extract("%*1$d").positional.empty());
    check(extract("%d %f %s").positional.size()==3);
    check(extract("{0} {name}").named.size()==2);
}
