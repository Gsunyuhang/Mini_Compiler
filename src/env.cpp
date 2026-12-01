#include "env.h"

namespace mc {

Value *Env::find(const std::string &name) {
  for (Env *e = this; e != nullptr; e = e->parent_) {
    auto it = e->vars_.find(name);
    if (it != e->vars_.end())
      return &it->second;
  }
  return nullptr;
}

void Env::define(const std::string &name, Value v) {
  vars_[name] = std::move(v);
}

} // namespace mc