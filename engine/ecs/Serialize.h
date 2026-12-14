#pragma once
// Minimal binary archive used by the ECS serialisation hooks. No dependencies. Little-endian host assumed (all supported targets: arm64, x86-64).
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>
namespace nx { namespace ecs {
class ByteSink {
public:
  std::vector<uint8_t> bytes;
  void raw(const void* p,size_t n){ const uint8_t* b=(const uint8_t*)p; bytes.insert(bytes.end(),b,b+n); }
  template<class T> void put(const T& v){ static_assert(std::is_trivially_copyable<T>::value,"put<T>: T must be trivially copyable"); raw(&v,sizeof v); }
  void putString(const std::string& s){ put<uint32_t>((uint32_t)s.size()); raw(s.data(),s.size()); }
  size_t size()const{ return bytes.size(); }
};
// Never reads out of bounds: every failed read sets ok()==false and returns zero/empty; callers check ok() at the end (or after each field).
class ByteSource {
public:
  ByteSource(const uint8_t* p,size_t n):p_(p),n_(n){}
  explicit ByteSource(const std::vector<uint8_t>& v):p_(v.data()),n_(v.size()){}
  bool raw(void* out,size_t n){ if(!ok_||n>n_-pos_){ ok_=false; return false; } if(n) std::memcpy(out,p_+pos_,n); pos_+=n; return true; }
  template<class T> T get(){ static_assert(std::is_trivially_copyable<T>::value,"get<T>: T must be trivially copyable"); T v{}; raw(&v,sizeof v); return v; }
  std::string getString(){ uint32_t n=get<uint32_t>(); if(!ok_||n>n_-pos_){ ok_=false; return {}; } std::string s((const char*)p_+pos_,n); pos_+=n; return s; }
  bool skip(size_t n){ if(!ok_||n>n_-pos_){ ok_=false; return false; } pos_+=n; return true; }
  bool ok()const{ return ok_; } size_t pos()const{ return pos_; } size_t remaining()const{ return n_-pos_; }
  ByteSource sub(size_t n){ if(!ok_||n>n_-pos_){ ok_=false; return ByteSource(nullptr,0); } ByteSource s(p_+pos_,n); pos_+=n; return s; }   // bounded window
private:
  const uint8_t* p_; size_t n_, pos_=0; bool ok_=true;
};
}}
