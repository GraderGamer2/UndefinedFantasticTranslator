#include "numeric_format.hpp"
#include <stdexcept>
int main(){
    using uft::numeric::canonical;
    auto check=[](bool v){if(!v)throw std::runtime_error("Numeric format regression");};
    check(canonical("1,234.50","en")==canonical("1.234,50","id"));
    check(canonical("1,234.50","en")==canonical("1~234,50","fr"));
    check(canonical("1,234.50","en")==canonical("1G234D50","ar"));
    check(canonical("-12.5%","en")==canonical("-12,5%","de"));
    check(canonical("1.234","en")!=canonical("1.234","id"));
    check(canonical("1,234","en")!=canonical("1,234","id"));
    check(canonical("12,34","en").starts_with("raw:"));
    check(canonical("0,123","en").starts_with("raw:"));
    check(canonical("1,234,567","en")=="num:1234567");
    check(canonical("1,234,56","en").starts_with("raw:"));
    check(canonical("1.2.3","en").starts_with("raw:"));
    check(canonical("08:30","en")=="raw:08:30");
    check(canonical("2026-12-03","id")=="raw:2026-12-03");
    check(canonical("001","en")!=canonical("1","id"));
    check(canonical("1.20","en")!=canonical("1,2","id"));
    check(canonical("12%","en")!=canonical("12","id"));
    check(canonical("1,234.50","en")!=canonical("1,234.50","id"));
    check(canonical("1~23","fr").starts_with("raw:"));
    check(canonical("1D23","id").starts_with("raw:"));
    check(canonical("1","unknown")=="raw:1");
    check(canonical("1.25E-3","en")=="num:1.25e-3");
    check(canonical("1.25E-3","en")==canonical("1,25e-3","id"));
    check(canonical("1e-3","en")!=canonical("1e3","id"));
    check(canonical("1e+3","en")==canonical("1E3","id"));
    check(canonical("1.20e3","en")!=canonical("1,2e3","id"));
    check(canonical("1e03","en")!=canonical("1e3","id"));
    check(canonical("1e-3%","en")=="num:1e-3%");
    for(auto bad:{"1e","1e+","1e-","1e2e3","1e2.3","2026-12-03e2","e2"})
        check(canonical(bad,"en").starts_with("raw:"));
}
