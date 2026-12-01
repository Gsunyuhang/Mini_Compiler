// mc —— mini-compiler 的驱动程序
//
// 用法：
//   mc <file.mc>            打印 token 流（W1）
//   mc --tokens <file.mc>   同上
//   mc --expr <file.mc>     把文件当单个表达式解析，打印 AST（W2-M1）
//   mc --ast <file.mc>      把文件当完整程序解析，打印 AST（W2-M2）

#include "interp.h"
#include "irgen.h"
#include "irinterp.h"
#include "lexer.h"
#include "llvmemit.h"
#include "parser.h"
#include "pass.h"
#include "sema.h"
#include "ssa.h"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::string readFile(const char *path) {
  std::ifstream in(path, std::ios::binary);
  if (!in)
    throw std::runtime_error(std::string("cannot open file: ") + path);
  std::ostringstream buf;
  buf << in.rdbuf();
  return buf.str();
}

void dumpTokens(const std::vector<mc::Token> &tokens) {
  for (const mc::Token &t : tokens) {
    const char *name = mc::tokName(t.kind);
    if (t.kind == mc::Tok::Eof)
      std::printf("%d:%d %s <eof>\n", t.line, t.col, name);
    else
      std::printf("%d:%d %s %s\n", t.line, t.col, name, t.text.c_str());
  }
}

} // namespace

int main(int argc, char **argv) {
  const char *mode = "tokens";
  const char *path = nullptr;
  bool opt = false;

  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--opt") == 0)
      opt = true;
    else if (std::strcmp(argv[i], "--expr") == 0)
      mode = "expr";
    else if (std::strcmp(argv[i], "--ast") == 0)
      mode = "ast";
    else if (std::strcmp(argv[i], "--check") == 0)
      mode = "check";
    else if (std::strcmp(argv[i], "--run") == 0)
      mode = "run";
    else if (std::strcmp(argv[i], "--emit-ir") == 0)
      mode = "emit-ir";
    else if (std::strcmp(argv[i], "--run-ir") == 0)
      mode = "run-ir";
    else if (std::strcmp(argv[i], "--emit-ssa") == 0)
      mode = "emit-ssa";
    else if (std::strcmp(argv[i], "--run-ssa") == 0)
      mode = "run-ssa";
    else if (std::strcmp(argv[i], "--emit-llvm") == 0)
      mode = "emit-llvm";
    else if (std::strcmp(argv[i], "--tokens") == 0)
      mode = "tokens";
    else
      path = argv[i];
  }

  if (!path) {
    std::cerr << "usage: mc [--tokens|--expr|--ast] <file.mc>\n";
    return 2;
  }

  try {
    std::string src = readFile(path);

    mc::Lexer lexer(std::move(src));
    std::vector<mc::Token> tokens = lexer.tokenize();

    if (std::strcmp(mode, "tokens") == 0) {
      dumpTokens(tokens);
      return 0;
    }

    mc::Parser parser(std::move(tokens));

    if (std::strcmp(mode, "expr") == 0) {
      mc::ExprPtr e = parser.parseExpr();
      parser.expectEof();
      e->dump(std::cout, 0);
    } else if (std::strcmp(mode, "check") == 0) {
      std::unique_ptr<mc::Program> p = parser.parseProgram();
      mc::Sema sema;
      if (sema.analyze(*p)) {
        std::cout << "OK\n";
        return 0;
      }
      for (const std::string &msg : sema.errors())
        std::cerr << "error: " << msg << "\n";
      return 1;
    } else if (std::strcmp(mode, "run") == 0) {
      std::unique_ptr<mc::Program> p = parser.parseProgram();
      mc::Sema sema;
      if (!sema.analyze(*p)) {
        for (const std::string &msg : sema.errors())
          std::cerr << "error: " << msg << "\n";
        return 1;
      }
      mc::Interpreter interp;
      interp.run(*p);
      return 0;
    } else if (std::strcmp(mode, "emit-ir") == 0 ||
               std::strcmp(mode, "run-ir") == 0 ||
               std::strcmp(mode, "emit-ssa") == 0 ||
               std::strcmp(mode, "run-ssa") == 0 ||
               std::strcmp(mode, "emit-llvm") == 0) {
      std::unique_ptr<mc::Program> p = parser.parseProgram();
      mc::Sema sema;
      if (!sema.analyze(*p)) {
        for (const std::string &msg : sema.errors())
          std::cerr << "error: " << msg << "\n";
        return 1;
      }

      mc::IRGen gen;
      mc::IRProgram ir = gen.run(*p);

      if (opt)
        mc::optimize(ir);

      if (std::strcmp(mode, "emit-ir") == 0) {
        ir.dump(std::cout);
        return 0;
      }
      if (std::strcmp(mode, "run-ir") == 0) {
        mc::IRInterp ip;
        ip.run(ir);
        return 0;
      }

      // ---- SSA ----
      mc::IRProgram ssa;
      for (const auto &fn : ir.funcs)
        ssa.funcs.push_back(mc::toSSA(fn));

      if (std::strcmp(mode, "emit-ssa") == 0) {
        ssa.dump(std::cout);
        return 0;
      }

      if (std::strcmp(mode, "emit-llvm") == 0) {
        std::cout << mc::emitLLVM(ssa);
        return 0;
      }

      mc::IRInterp ip;
      ip.run(ssa);
      return 0;
    } else {
      std::unique_ptr<mc::Program> p = parser.parseProgram();
      p->dump(std::cout, 0);
    }
    return 0;

  } catch (const mc::LexError &e) {
    std::cerr << "lex error at " << e.line << ":" << e.col << ": " << e.what()
              << "\n";
    return 1;
  } catch (const mc::ParseError &e) {
    std::cerr << "parse error at " << e.line << ":" << e.col << ": " << e.what()
              << "\n";
    return 1;
  } catch (const std::exception &e) {
    std::cerr << "error: " << e.what() << "\n";
    return 1;
  }
}