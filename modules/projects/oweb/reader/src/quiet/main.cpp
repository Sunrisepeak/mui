// oweb-reader-quiet: the program without what runs a page's live examples and without the agent surface — what every
// page needs. Its functions are the world's first part (build.mcpp's `part`); what the programs with more have beyond
// them is fetched when it is needed: the agents' when one first asks, the examples' by a page that holds one.
import oweb.reader;

int main(int argc, char** argv) { return oweb::reader::program(argc, argv, nullptr, nullptr); }
