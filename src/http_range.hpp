#pragma once
#include <charconv>
#include <cstdint>
#include <string_view>

namespace uft::http {
// Check a single Content-Range on a resumed, open-ended byte request.
// A valid partial response covers exactly the requested suffix of the
// registered asset. Unknown totals, duplicate ranges and malformed fields
// must not be allowed to extend a resumable staging file.
inline bool matches_suffix(std::string_view value,std::uintmax_t offset,std::uintmax_t total) noexcept {
    if(!offset||offset>=total)return false;
    while(!value.empty()&&(value.front()==' '||value.front()=='\t'))value.remove_prefix(1);
    while(!value.empty()&&(value.back()==' '||value.back()=='\t'))value.remove_suffix(1);
    if(!value.starts_with("bytes "))return false;
    value.remove_prefix(6);
    auto parse=[](std::string_view v,std::uintmax_t& n){
        if(v.empty())return false;
        const auto [p,e]=std::from_chars(v.data(),v.data()+v.size(),n);
        return e==std::errc{}&&p==v.data()+v.size();
    };
    const auto dash=value.find('-'),slash=value.find('/');
    if(dash==std::string_view::npos||slash==std::string_view::npos||dash>=slash)return false;
    std::uintmax_t start=0,end=0,size=0;
    return parse(value.substr(0,dash),start)&&parse(value.substr(dash+1,slash-dash-1),end)&&
        parse(value.substr(slash+1),size)&&start==offset&&end==total-1&&size==total;
}
}
