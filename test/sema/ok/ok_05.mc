// int 可以隐式提升成 float
float scale(int x) {
  return x * 0.5;
}

int main() {
  float y = 3;
  print(scale(4));
  return 0;
}