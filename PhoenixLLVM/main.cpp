#include<iostream>
#include<fstream>
#include <sstream>
#include <string>
#include <filesystem>
#include "lexer.h"
#include "parser.h"
#include "ast.h"
#include "semantic.h"
#include "irbuilder.h"
#include<windows.h>

int main(int argc, char* argv[])
{
    if (argc < 2)
    {
        std::cerr << "Usage: PhoenixLLVM <source_file> [-o <output_file>]\n";
        return 1;
    }
    else {
        std::string argument = argv[1];

        if (argument == "--help")
        {
            std::cout
                << "Phoenix Compiler\n\n"
                << "Usage:\n"
                << "  PhoenixLLVM <source_file> [options]\n\n"
                << "Options:\n"
                << "  -o <file>       Set output executable path\n"
                << "  --help          Display this help message\n"
                << "  --version       Display compiler version\n";

            return 0;
        }else

        if (argument == "--version")
        {
            std::cout << "Phoenix Compiler version 0.1.0\n";
            return 0;
        }
    }
    std::filesystem::path sourcePath = argv[1];
    std::string extension = sourcePath.extension().string();

    std::transform(
        extension.begin(),
        extension.end(),
        extension.begin(),
        [](unsigned char c) { return std::tolower(c); }
    );

    if (extension != ".phx")
    {
        std::cerr << extension;
        std::cerr << "Error: Phoenix only accepts .phx source files.\n";
        return 1;
    }

    std::filesystem::path outputPath = sourcePath;
    outputPath.replace_extension(".exe");

    for (int i = 2; i < argc; ++i)
    {
        std::string argument = argv[i];

        if (argument == "-o")
        {
            if (i + 1 >= argc)
            {
                std::cerr << "Error: -o requires an output filename.\n";
                return 1;
            }

            outputPath = argv[++i];
        }
        else
        {
            std::cerr << "Error: Unknown argument: " << argument << '\n';
            return 1;
        }
    }

    if (!std::filesystem::exists(sourcePath))
    {
        std::cerr << "Error: Source file does not exist: "
            << sourcePath.string() << '\n';
        return 1;
    }
    std::ifstream file(sourcePath);
    if (!file.is_open())
    {
        std::cerr << "Error: Could not open source file.\n";
        return 1;
    }

    llvm:


    std::stringstream buffer;
    buffer << file.rdbuf();
    const std::string& contents = buffer.str();


    std::unique_ptr<program> p;
    try {
        Parser _parser(contents);
        p = _parser.parse();
        checker checker;
        checker.check(*p);
        CodeGenerator g;
        g.generate(*p, outputPath);
    }
    catch (const LexerError& error) {
        std::cerr << "Lexer Error : " << error.what() << '\n';
        return 1;
    }
    catch (const ParserError& error) {
        std::cerr << "Parser Error : " << error.what() << '\n';
        return 1;
    }
    catch (const CheckerError& error) {
        std::cerr << "Checker Error : " << error.what() << '\n';
        return 1;
    }
    catch (const std::runtime_error& error) {
        std::cerr << "RuntimeError : " << error.what() << '\n';
        return 1;
    }

}
