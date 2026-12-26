// mstudio — Meng Studio's command line.
import std;
import mstudio.cli;

int main(int argc, char** argv) {
    std::vector<std::string> args(argv, argv + argc);
    return mstudio::cli::run(args, std::cout, std::cerr);
}
