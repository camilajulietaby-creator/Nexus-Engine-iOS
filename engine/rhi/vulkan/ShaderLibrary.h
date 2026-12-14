#pragma once
// Maps shader FUNCTION NAMES (the strings of rhi::PipelineDesc, e.g. "vs_main") to SPIR-V modules.
// Manifest (json, produced by E05 into the shader build dir; paths are relative to the manifest file) accepts any of:
//   {"functions":{"vs_main":"scene.vert.spv","fs_opaque":{"file":"scene.frag.spv","entry":"main"}}}
//   {"vs_main":"scene.vert.spv", ...}
//   {"shaders":[{"function":"vs_main","file":"scene.vert.spv","entry":"main"}, ...]}
// The module file is read lazily on first lookup. Modules can also be registered programmatically (addModule).
#include <cstdint>
#include <map>
#include <string>
#include <vector>
namespace nx::rhi::vk {
class ShaderLibrary {
public:
  struct Module { std::vector<uint32_t> words; std::string entry="main"; };
  bool loadManifest(const std::string& manifestPath,std::string* error=nullptr);   // merges into the library; false on unreadable / malformed json
  void addModule(const std::string& function,std::vector<uint32_t> words,const std::string& entry="main");
  // nullptr when the function is unknown or its file cannot be read (reason in lastError()).
  const Module* find(const std::string& function);
  bool has(const std::string& function)const{ return modules_.count(function)||files_.count(function); }
  size_t size()const{ return modules_.size()+files_.size(); }
  const std::string& lastError()const{ return error_; }
private:
  struct FileRef { std::string path, entry; };
  std::map<std::string,Module> modules_; std::map<std::string,FileRef> files_; std::string error_;
};
}
