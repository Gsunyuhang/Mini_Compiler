#include "symbol.h"

namespace mc {

Symbol *Scope::lookupLocal(const std::string &name) {
  auto it = names_.find(name);
  if (it == names_.end())
    return nullptr;
  return &it->second;
}

Symbol *Scope::lookup(const std::string &name) {
  // 从本层开始，一层层往外找——这就是"内层遮蔽外层"的实现
  for (Scope *s = this; s != nullptr; s = s->parent_) {
    if (Symbol *sym = s->lookupLocal(name))
      return sym;
  }
  return nullptr;
}

bool Scope::declare(const Symbol &sym) {
  if (names_.find(sym.name) != names_.end())
    return false; // 同层重名
  names_.emplace(sym.name, sym);
  return true;
}

} // namespace mc