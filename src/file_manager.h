#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <sstream> // std::stringstream

// Boost Filesystem namespace kısaltması
namespace fs = boost::filesystem;

struct File
{
    std::string path; // const char* yerine string (Güvenlik için)
    uintmax_t size;   // Dosya boyutu (byte)
    int lines;        // Satır sayısı
};

class CFileManager
{
public:
    // Klasördeki dosyaları listeler ve detaylarını doldurur
    std::vector<File> list_directory(const std::string &directory_path);
    // Dosyayı okur ve string olarak döner
    std::string read_file(const std::string &file_path);

    // Dosyaya içerik yazar (Varsa üzerine yazar)
    void write_file(const std::string &file_path, const std::string &content);

private:
    // Yardımcı Fonksiyon: Satır sayma (Performanslı)
    int count_lines(const fs::path &filepath);
};