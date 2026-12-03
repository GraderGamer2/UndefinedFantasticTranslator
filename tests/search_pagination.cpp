#include "search_pagination.hpp"
#include <stdexcept>
#include <string>
using namespace uft::search_pagination;
int main(){
    auto check=[](bool ok){if(!ok)throw std::runtime_error("Search pagination regression");};
    auto next=parse(R"(<https://huggingface.co/api/models?cursor=abc%2Bdef&limit=100>; rel="next")");
    check(next.state==State::next&&next.url=="https://huggingface.co/api/models?cursor=abc%2Bdef&limit=100");
    check(parse(R"(<https://huggingface.co/api/models?a=1>; rel="prev", <https://huggingface.co/api/models?a=2>; rel="next")").state==State::next);
    check(parse(R"(<https://huggingface.co/api/models?a=1>; rel="prev")").state==State::end);
    check(parse(R"(<https://evil.example/api/models?a=1>; rel="next")").state==State::invalid);
    check(parse(R"(<https://huggingface.co.evil.example/api/models?a=1>; rel="next")").state==State::invalid);
    check(parse(R"(<https://huggingface.co@evil.example/api/models?a=1>; rel="next")").state==State::invalid);
    check(parse(R"(<http://huggingface.co/api/models?a=1>; rel="next")").state==State::invalid);
    check(parse(R"(<https://huggingface.co/api/datasets?a=1>; rel="next")").state==State::invalid);
    check(parse(R"(<https://huggingface.co/api/models?a=1#fragment>; rel="next")").state==State::invalid);
    check(parse(R"(<https://huggingface.co/api/models?a=1>; rel="next", <https://huggingface.co/api/models?a=2>; rel="next")").state==State::invalid);
    check(parse(R"(<https://huggingface.co/api/models?a=1>; rel="next",)").state==State::invalid);
    check(parse(R"(<https://huggingface.co/api/models?a=1>; rel="next"; title="x")").state==State::invalid);
    check(parse(R"(<https://huggingface.co/api/models?a=1>; rel=next)").state==State::invalid);
    check(parse("").state==State::invalid);
    check(parse(std::string(8193,'x')).state==State::invalid);
    check(!safe_url("https://huggingface.co/api/models?"));
    check(!safe_url("https://huggingface.co/api/models?x=\\bad"));
    check(!safe_url("https://huggingface.co/api/models?x=bad value"));
    check(!safe_url(std::string(endpoint)+std::string(4096,'x')));
    check(parse(R"(<https://huggingface.co/api/models?x=a,b>; rel="next")").state==State::next);
}
