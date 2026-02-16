#include <iostream>
#include <vector>
#include <string>
#include <fstream>
#include <sstream> // std::stringstream
#include <boost/filesystem.hpp>
#include "../include/file_manager.h"

// Boost Filesystem namespace kısaltması
namespace fs = boost::filesystem;

std::vector<File> CFileManager::list_directory(const std::string &directory_path)
{
    std::vector<File> files;
    fs::path dir_path(directory_path);

    try
    {
        if (!fs::exists(dir_path) || !fs::is_directory(dir_path))
        {
            std::cerr << "Hata: Klasor bulunamadi -> " << directory_path << "\n";
            return files;
        }

        // C++11 Range-based for loop (Directory Iterator)
        for (const auto &entry : fs::directory_iterator(dir_path))
        {
            if (fs::is_regular_file(entry.status()))
            {
                File f;
                f.path = entry.path().string();      // Full path
                f.size = fs::file_size(entry);       // Byte cinsinden boyut
                f.lines = count_lines(entry.path()); // Satır sayısını hesapla

                // C++20: vector'e move semantics ile ekleme
                files.push_back(std::move(f));
            }
        }
    }
    catch (const fs::filesystem_error &ex)
    {
        std::cerr << "Boost Filesystem Hatasi: " << ex.what() << "\n";
    }

    return files;
}

std::string CFileManager::read_file(const std::string &file_path)
{
    std::ifstream file(file_path);
    if (!file.is_open())
    {
        std::cerr << "Hata: Dosya acilamadi -> " << file_path << "\n";
        return "";
    }

    // Buffer kullanarak tüm dosyayı tek seferde okuma (Hızlı)
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

void CFileManager::write_file(const std::string &file_path, const std::string &content)
{
    std::ofstream file(file_path); // Varsayılan: Truncate (içini silip yazar)
    if (!file.is_open())
    {
        std::cerr << "Hata: Dosya yazilamadi -> " << file_path << "\n";
        return;
    }

    file << content;
    // Scope bitince dosya otomatik kapanır (RAII)
}

int CFileManager::count_lines(const fs::path &filepath)
{
    std::ifstream file(filepath.string());
    if (!file.is_open())
        return 0;

    // std::count ve istreambuf_iterator ile çok hızlı satır sayma
    // requires <algorithm>
    return std::count(std::istreambuf_iterator<char>(file),
                      std::istreambuf_iterator<char>(), '\n');
}