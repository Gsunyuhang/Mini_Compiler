// 用 CUDA driver API 加载我们编译器生成的 cubin 并启动 kernel
#include <cuda.h>

#include <cstdio>
#include <cstdlib>

#define CHK(x)                                                                 \
  do {                                                                         \
    CUresult r_ = (x);                                                         \
    if (r_ != CUDA_SUCCESS) {                                                  \
      const char *s_ = "?";                                                    \
      cuGetErrorString(r_, &s_);                                               \
      std::printf("CUDA error at %s:%d: %s\n", __FILE__, __LINE__, s_);        \
      return 1;                                                                \
    }                                                                          \
  } while (0)

int main(int argc, char **argv) {
  if (argc < 2) {
    std::printf("usage: host <kernel.cubin>\n");
    return 2;
  }
  const char *cubin = argv[1];
  const int N = 256;

  CHK(cuInit(0));
  CUdevice dev;
  CHK(cuDeviceGet(&dev, 0));
  CUcontext ctx;
  CHK(cuCtxCreate(&ctx, 0, dev));

  CUmodule mod;
  CHK(cuModuleLoad(&mod, cubin));
  CUfunction fn;
  CHK(cuModuleGetFunction(&fn, mod, "vecadd"));

  int *h_a = new int[N];
  int *h_b = new int[N];
  int *h_c = new int[N];
  for (int i = 0; i < N; ++i) {
    h_a[i] = i;
    h_b[i] = i * 2;
    h_c[i] = 0;
  }

  CUdeviceptr d_a, d_b, d_c;
  CHK(cuMemAlloc(&d_a, N * sizeof(int)));
  CHK(cuMemAlloc(&d_b, N * sizeof(int)));
  CHK(cuMemAlloc(&d_c, N * sizeof(int)));
  CHK(cuMemcpyHtoD(d_a, h_a, N * sizeof(int)));
  CHK(cuMemcpyHtoD(d_b, h_b, N * sizeof(int)));

  int n = N;
  void *args[] = {&d_a, &d_b, &d_c, &n};
  CHK(cuLaunchKernel(fn, 1, 1, 1, N, 1, 1, 0, 0, args, 0));
  CHK(cuCtxSynchronize());

  CHK(cuMemcpyDtoH(h_c, d_c, N * sizeof(int)));

  int bad = 0;
  for (int i = 0; i < N; ++i)
    if (h_c[i] != h_a[i] + h_b[i])
      ++bad;

  std::printf("N=%d  wrong=%d\n", N, bad);
  std::printf("c[0..4] = %d %d %d %d %d\n", h_c[0], h_c[1], h_c[2], h_c[3],
              h_c[4]);
  std::printf("%s\n", bad == 0 ? "PASS" : "FAIL");

  cuMemFree(d_a);
  cuMemFree(d_b);
  cuMemFree(d_c);
  cuModuleUnload(mod);
  cuCtxDestroy(ctx);
  delete[] h_a;
  delete[] h_b;
  delete[] h_c;
  return bad == 0 ? 0 : 1;
}