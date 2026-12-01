// 内层块里的 x 遮蔽外层的 x，两个都是合法声明
int main() {
  int x = 1;
  {
    int x = 2;
    print(x);
  }
  print(x);
  return 0;
}