#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include "summary.hpp"

int main(int argc, char** argv) {
  try {
    for (int i = 1; i < argc; ++i) {
      std::ifstream file(argv[i]);
      std::string line, mode;
      if (!std::getline(file,line) || line != "mode,phase,index,token,trigger_note,expected_note,gap_ms,status,rtt_us")
        throw std::runtime_error(std::string("Keine Benchmark-CSV: ") + argv[i]);
      int n = 0;
      std::vector<int> values;
      while (std::getline(file, line)) {
        std::istringstream row(line);
        std::array<std::string,9> fields;
        for (auto& f : fields) std::getline(row, f, ',');
        if (fields[1] == "warmup") continue;
        if (mode.empty()) mode = fields[0];
        if (mode != fields[0] || fields[1] != "sample" || std::stoi(fields[2]) != n)
          throw std::runtime_error("Inkonsistente Messreihe");
        ++n;
        if (fields[7] == "ok") values.push_back(std::stoi(fields[8]));
      }
      std::cout << argv[i] << " " << mode << " ";
      bench::summary(values,n);
    }
  } catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}
