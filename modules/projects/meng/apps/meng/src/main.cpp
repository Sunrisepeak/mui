// meng — the toolchain whole: its command line (meng::cli::run), and nothing else.
import std;
import meng.cli;

int main(int argc, char** argv) {
    const std::vector<std::string> arguments(argv, argv + argc);
    return meng::cli::run(arguments, std::cin, std::cout, std::cerr);
}
