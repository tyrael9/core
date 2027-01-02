#ifndef MANGOS_CORE_RUNTIME_IDENTITY_H
#define MANGOS_CORE_RUNTIME_IDENTITY_H
#include "Runtime/StrongIdentity.h"
namespace CoreRuntime
{
struct ItemUseDispatchIdentityTag {};
struct SpellRuntimeIdentityTag {};
using ItemUseDispatchId = RuntimeIdentity::StrongIdentity<ItemUseDispatchIdentityTag>;
using SpellRuntimeId = RuntimeIdentity::StrongIdentity<SpellRuntimeIdentityTag>;
} // namespace CoreRuntime
#endif
