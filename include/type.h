#pragma once

namespace mc {

// 语言的类型。
// Error 是个特殊值：一旦某个表达式出错，就给它 Error，
// 上层看到 Error 就不再报错，避免一个错引发十几个连锁错误。
enum class Type {
  Unknown,
  Error,
  Void,
  Bool,
  Int,
  Float,
  IntArray,
  FloatArray,
};

const char *typeName(Type t);

bool isNumeric(Type t);  // Int / Float
bool isArray(Type t);    // IntArray / FloatArray
bool isError(Type t);    // Error 或 Unknown

// 数组 -> 元素类型；非数组返回 Unknown
Type elemType(Type t);

// 赋值兼容性：类型相同，或者 float <- int 的隐式提升
bool assignable(Type target, Type value);

// 算术提升：int + float -> float
Type promote(Type a, Type b);

} // namespace mc