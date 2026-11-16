#pragma once

namespace Sharp::Scripting {

class ShRuntime;

void RegisterCoreBindings(ShRuntime& runtime);
void RegisterMathBindings(ShRuntime& runtime);

} // namespace Sharp::Scripting