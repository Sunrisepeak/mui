// The service: the tables of the directory it is started in, served over its standard streams until its input ends.
import std;
import meng.agent;
import mstudio.example.tables;

int main() {
    mstudio::example::Tables tables(std::filesystem::current_path());
    meng::agent::SubjectSession session({&tables});
    return meng::agent::serve(session, std::cin, std::cout);
}
