#include "catalog_filter.hpp"
#include <stdexcept>
using namespace uft::catalog;
int main(){
    auto check=[](bool v){if(!v)throw std::runtime_error("Catalog filter regression");};
    auto all=matching(Family::all,false,"en","id");
    check(all.count==5&&all.at(4)==marian_index&&all.position(4)==4);
    check(all.at(999)==no_model&&all.position(999)==no_model);
    auto nmt=matching(Family::nmt,true,"en","id");
    check(nmt.count==2&&nmt.at(0)==0&&nmt.at(1)==marian_index);
    auto reverse=matching(Family::all,true,"id","en");
    check(reverse.count==4&&reverse.position(marian_index)==no_model);
    auto norwegian=matching(Family::all,true,"en","nn");
    check(norwegian.count==1&&norwegian.at(0)==0);
    check(matching(Family::llm,true,"nb","en").count==0);
    check(matching(Family::all,true,"en","en").count==0);
    check(matching(Family::all,true,"auto","id").count==5);
    check(matching(Family::all,true,"auto","en").count==4);
    check(matching(Family::all,true,"auto","unknown").count==0);
    check(matching(Family::all,true,"unknown","id").count==0);
    check(matching(Family::all,true,"en","auto").count==0);
    check(matching(Family::all,false,"en","id","HY-MT q6").at(0)==2);
    check(matching(Family::all,false,"en","id","  manancode  OPUS ").at(0)==marian_index);
    check(matching(Family::nmt,false,"en","id","Q4").count==0);
    check(matching(Family::all,false,"en","id","unregistered").count==0);
    check(matching(Family::all,false,"en","id"," \t").count==5);
    check(matching(Family::all,false,"en","id",std::string(513,'x')).count==0);
    check(!supports_pair(no_model,"en","id"));
    check(matching(static_cast<Family>(99),false,"en","id").count==0);
}
