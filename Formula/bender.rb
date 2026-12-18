# AI-authored Homebrew formula. HEAD-only until Bender has its own release.
class Bender < Formula
  desc "Dynamic Lisp with a bytecode VM and native compiler"
  homepage "https://selfdotsend.com/Bender/"
  head "https://github.com/metacritical/Bender.git", branch: "master"
  license "MIT"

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
