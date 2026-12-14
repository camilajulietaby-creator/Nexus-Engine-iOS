#include "ShaderLibrary.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
namespace nx::rhi::vk {
namespace {
// Minimal json reader (strings, objects, arrays, scalars) -- enough for the manifest, no external dependency.
struct J { enum T { Null, Str, Obj, Arr, Other } t=Null; std::string s; std::map<std::string,J> o; std::vector<J> a; };
struct P {
  const std::string& s; size_t i=0; bool ok=true;
  explicit P(const std::string& str):s(str){}
  void ws(){ while(i<s.size()&&std::isspace((unsigned char)s[i])) i++; }
  bool eat(char c){ ws(); if(i<s.size()&&s[i]==c){ i++; return true; } return false; }
  std::string str(){ std::string r; if(!eat('"')){ ok=false; return r; }
    while(i<s.size()&&s[i]!='"'){ char c=s[i++]; if(c=='\\'&&i<s.size()){ char e=s[i++]; switch(e){ case 'n': r+='\n'; break; case 't': r+='\t'; break; case 'u': i=std::min(s.size(),i+4); r+='?'; break; default: r+=e; } } else r+=c; }
    if(i>=s.size()) ok=false; else i++; return r; }
  J val(){ J v; ws(); if(i>=s.size()){ ok=false; return v; }
    char c=s[i];
    if(c=='"'){ v.t=J::Str; v.s=str(); }
    else if(c=='{'){ i++; v.t=J::Obj; if(!eat('}')){ do{ ws(); std::string k=str(); if(!ok) return v; if(!eat(':')){ ok=false; return v; } v.o[k]=val(); if(!ok) return v; }while(eat(',')); if(!eat('}')) ok=false; } }
    else if(c=='['){ i++; v.t=J::Arr; if(!eat(']')){ do{ v.a.push_back(val()); if(!ok) return v; }while(eat(',')); if(!eat(']')) ok=false; } }
    else { v.t=J::Other; while(i<s.size()&&s[i]!=','&&s[i]!='}'&&s[i]!=']'&&!std::isspace((unsigned char)s[i])) i++; }
    return v; }
};
std::string dirOf(const std::string& p){ size_t k=p.find_last_of("/\\"); return k==std::string::npos?std::string():p.substr(0,k+1); }
}
bool ShaderLibrary::loadManifest(const std::string& path,std::string* error){
  std::ifstream f(path,std::ios::binary); if(!f){ error_="cannot open manifest "+path; if(error) *error=error_; return false; }
  std::stringstream ss; ss<<f.rdbuf(); std::string text=ss.str(); P p(text); J root=p.val();
  if(!p.ok||root.t!=J::Obj){ error_="malformed manifest "+path; if(error) *error=error_; return false; }
  const std::string base=dirOf(path);
  auto add=[&](const std::string& fn,const J& v){
    FileRef r; r.entry="main";
    if(v.t==J::Str) r.path=v.s;
    else if(v.t==J::Obj){ auto it=v.o.find("file"); if(it==v.o.end()) it=v.o.find("spv"); if(it==v.o.end()||it->second.t!=J::Str) return; r.path=it->second.s;
      auto e=v.o.find("entry"); if(e!=v.o.end()&&e->second.t==J::Str) r.entry=e->second.s; }
    else return;
    if(!r.path.empty()&&r.path[0]!='/') r.path=base+r.path;
    files_[fn]=r; modules_.erase(fn); };
  auto fnIt=root.o.find("functions");
  if(fnIt!=root.o.end()&&fnIt->second.t==J::Obj){ for(auto& kv:fnIt->second.o) add(kv.first,kv.second); }
  else if(root.o.count("shaders")&&root.o["shaders"].t==J::Arr){
    for(auto& e:root.o["shaders"].a){ if(e.t!=J::Obj) continue; auto n=e.o.find("function"); if(n==e.o.end()) n=e.o.find("name"); if(n==e.o.end()||n->second.t!=J::Str) continue; add(n->second.s,e); } }
  else for(auto& kv:root.o) add(kv.first,kv.second);
  return true;
}
void ShaderLibrary::addModule(const std::string& fn,std::vector<uint32_t> words,const std::string& entry){ Module m; m.words=std::move(words); m.entry=entry; modules_[fn]=std::move(m); files_.erase(fn); }
const ShaderLibrary::Module* ShaderLibrary::find(const std::string& fn){
  auto m=modules_.find(fn); if(m!=modules_.end()) return &m->second;
  auto f=files_.find(fn); if(f==files_.end()){ error_="unknown shader function "+fn; return nullptr; }
  std::ifstream in(f->second.path,std::ios::binary|std::ios::ate); if(!in){ error_="cannot open "+f->second.path+" for function "+fn; return nullptr; }
  const std::streamsize n=in.tellg(); if(n<20||n%4){ error_="invalid SPIR-V size in "+f->second.path; return nullptr; }
  in.seekg(0); Module mod; mod.words.resize((size_t)n/4); in.read((char*)mod.words.data(),n); mod.entry=f->second.entry;
  if(mod.words[0]!=0x07230203u){ error_="bad SPIR-V magic in "+f->second.path; return nullptr; }
  files_.erase(f); return &(modules_[fn]=std::move(mod));
}
}
