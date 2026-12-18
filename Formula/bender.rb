# AI-authored Homebrew formula. Pin the Bender tag and exact source commit.
class Bender < Formula
  desc "Dynamic Lisp with a bytecode VM and native compiler"
  homepage "https://selfdotsend.com/Bender/"
  url "https://github.com/metacritical/Bender.git",
      tag:      "v1.0.0",
      revision: "e3a209cf52a7efd0da175226334870ce550f8da1"
  license "MIT"
  head "https://github.com/metacritical/Bender.git", branch: "master"

  depends_on :macos

  def install
    ENV["BENDER_NO_PROFILE"] = "1"
    system "make", "install", "PREFIX=#{prefix}", "NATIVE_EXECUTORS=1", "LDCONFIG="
  end

  test do
    ENV["BENDER_NO_PROFILE"] = "1"
    (testpath/"hello.ben").write <<~BENDER
      (import bender.clj.core :as clj)
      (print (clj/reduce + [1 2 3]))
    BENDER
    assert_equal "6\n", shell_output("#{bin}/bender hello.ben")
    system bin/"bender", "--aot", "hello.ben", "--native", "--no-auto-pgo", "-o", "hello"
    assert_equal "6\n", shell_output("./hello")
  end
end
