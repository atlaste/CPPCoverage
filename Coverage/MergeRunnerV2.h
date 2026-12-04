#pragma once

#include "base64.h"
#include "FileCallbackInfo.h"
#include "MergeRunner.h"

#include <filesystem>
#include <unordered_map>
#include <regex>

namespace TestFormat
{
  class TestNativeV2;
}

class MergeRunnerV2 : public IMergeRunner
{
public:
  friend class TestFormat::TestNativeV2;

  struct CodeCoverage
  {
    using Coverages = std::unordered_map<std::string, FileCoverageV2>;

    bool      _isSolutionFolder = true;
    Coverages _coverages;
  };
  
  using DictCoverage = std::unordered_map<std::string, CodeCoverage>;

  struct Result : public CoverageResult
  {
    DictCoverage _dict;

    size_t nbLineCovered(const std::filesystem::path& path) const override
    {
      for(const auto& item : _dict)
      {
        const auto search = item.second._coverages.find(path.string());
        if (search != item.second._coverages.cend())
        {
          return search->second._nbLinesCovered;
        }
      }
      return 0ull;
    }
    
    size_t nbCoveredFile() const override
    {
      size_t nb = 0;
      for(const auto& item : _dict)
      {
        nb += item.second._coverages.size();
      }
      return nb;
    }

		size_t nbFolders() const override
		{
			return _dict.size();
		}
  };

private:
  std::string clean(const std::string& content) const
  {
    // Need to remove return line (not supported by regex)
    const std::regex PatternClean("\r|\n|\t", std::regex_constants::ECMAScript);
    return  std::regex_replace(content, PatternClean, "");
  }

  std::string getDir(const std::string_view version, const std::string& line, bool& isSolutionDir) const
  {
    isSolutionDir = false;
    if(version == "2.1")
    {
      std::regex pattern(R"(<directory isSolutionPath=\"(\w*)\" path=\"([^\"]*)\")", std::regex_constants::ECMAScript | std::regex_constants::icase);
      std::smatch regex_result;
      std::regex_search(line, regex_result, pattern);
      if (!regex_result.ready())
      {
        return "";
      }

      isSolutionDir = regex_result.str(1) == "true";

      return regex_result.str(2);
    }
    else
    {
      std::regex pattern(R"(<directory path=\"([^\"]*)\")", std::regex_constants::ECMAScript | std::regex_constants::icase);
      std::smatch regex_result;
      std::regex_search(line, regex_result, pattern);
      if (!regex_result.ready())
      {
        return "";
      }
      return regex_result.str(1);
    }
  }

  void parseFile(const std::string& filename, std::istream& stream, CodeCoverage& codeCoverage, const std::string& fileline) const
  {
    try
    {
      // read whole data about file
      std::string filedata = fileline;
      std::string line;
      while (std::getline(stream, line))
      {
        static constexpr std::string_view END_FILE = "</file>";
        const auto pos = line.find(END_FILE);
        if (pos == std::string::npos)
        {
          filedata += clean(line);
        }
        else
        {
          filedata += clean(line.substr(0, pos + END_FILE.size()));
          break;
        }
      }

      std::regex pattern(R"(<file path=\"([^\"]*)\" md5=\"(\w{32})\"><stats nbLinesInFile=\"(\d*)\" nbLinesOfCode=\"(\d*)\" nbLinesCovered=\"(\d*)\"\/><coverage>([^<]*)<)",
                         std::regex_constants::ECMAScript | std::regex_constants::icase);
      std::smatch regex_result;
      std::regex_search(filedata, regex_result, pattern);
      if (!regex_result.ready())
      {
        return;
      }

      const auto filename = regex_result.str(1);
      const auto md5Code = regex_result.str(2);

      std::string values;
      Base64::Decode(regex_result.str(6), values);
      assert(values.size() % 2 == 0);

      FileCoverageV2 profile(values.size() / sizeof(FileCoverageV2::LineArray::value_type));
      profile._nbLinesFile = std::stoi(regex_result.str(3));
      profile._nbLinesCode = std::stoi(regex_result.str(4));
      profile._nbLinesCovered = std::stoi(regex_result.str(5));

      profile.md5Code = regex_result.str(2);
      std::memcpy(profile._code.data(), values.data(), values.size());

      codeCoverage._coverages[filename] = profile;
    }
    catch (const std::regex_error& e)
    {
      std::cerr << "Bad regexp: " << e.what() << std::endl;
    }
    catch (const std::runtime_error& e)
    {
      std::cerr << "Bad data into " << filename << " with error: " << e.what() << std::endl;
    }
  }

  DictCoverage makeDictionary(const std::string& filename) const
  {
    std::ifstream outputFile(filename.c_str(), std::fstream::in);
    if (!outputFile.is_open())
    {
      const std::string msg = "Merge failure: Impossible to open file: " + filename;
      throw std::exception(msg.c_str());
    }

    return createDictionary(filename, outputFile);
  }

  DictCoverage createDictionary(const std::string& filename, std::istream& stream) const
  {
    DictCoverage dictOutput;
    CodeCoverage codeCoverage;
    bool isSolutionDir = false;
    std::string currentDir;

    std::string version = "0";

    std::string line;
    while (std::getline(stream, line))
    {
      std::string lineClean = clean(line);
      line.clear();

      if (lineClean.starts_with("<CppCoverage"))
      {
        // Get version of file to retro-compability
        std::regex pattern(R"(<CppCoverage version=\"([\d\.]*)\">)",
                           std::regex_constants::ECMAScript | std::regex_constants::icase);
        std::smatch regex_result;
        std::regex_search(lineClean, regex_result, pattern);
        if (regex_result.ready())
        {
          version = regex_result.str(1);
        }
      }
      else if (lineClean.starts_with("<directory"))
      {
        currentDir = getDir(version, lineClean, isSolutionDir);
      }
      else if (lineClean.starts_with("<file"))
      {
        parseFile(filename, stream, codeCoverage, lineClean);
      }
      else if (lineClean.starts_with("</directory>"))
      {
        if (!codeCoverage._coverages.empty())
        {
          codeCoverage._isSolutionFolder = isSolutionDir;
          dictOutput[currentDir] = codeCoverage;
        }

        codeCoverage._coverages.clear();
        currentDir.clear();
      }
    }

    if (!codeCoverage._coverages.empty())
    {
      dictOutput[""] = codeCoverage;
    }

    return dictOutput;
  }


  DictCoverage::iterator findMainDirectory(const DictCoverage::const_iterator& itDirOutput, DictCoverage& dictMerge)
  {
    // Search is folder exists
		auto itDirMerge = dictMerge.find(itDirOutput->first);
    
    // If we don't found and it's a solutionDir, search if another solution dir exists inside data.
    if ( itDirMerge == dictMerge.cend() && itDirOutput->second._isSolutionFolder )
    {
      itDirMerge = std::find_if(dictMerge.begin(), dictMerge.end(), [](const auto& data)
      {
        return data.second._isSolutionFolder;
      });
    }
    return itDirMerge;
  }

  void merge(const DictCoverage& dictOutput)
  {
    // Parsing Output
    auto itDirOutput = dictOutput.cbegin();
    while (itDirOutput != dictOutput.cend())
    {
      // Search this file into the merge dict
      auto itDirMerge = findMainDirectory(itDirOutput, dictMerge);
      if (itDirMerge != dictMerge.cend())
      {
        auto itFileOutput = itDirOutput->second._coverages.cbegin();
        while (itFileOutput != itDirOutput->second._coverages.cend())
        {
          auto fileMerge = itDirMerge->second._coverages.find(itFileOutput->first);
          if ( fileMerge != itDirMerge->second._coverages.cend() )
          {
            if (!fileMerge->second.merge(itFileOutput->second))
            {
              // Source is different from both version ?
              std::cerr << "Merge warning: impossible to merge " << fileMerge->first << ": size between src/dst is not same." << std::endl;
            }
          }
          else // if is existing into itDirMerge only -> copy
          {
            itDirMerge->second._coverages[itFileOutput->first] = itFileOutput->second;
          }
          ++itFileOutput;
        }
      }
      else // if is existing into itDirOutput only -> copy
      {
        dictMerge[itDirOutput->first] = itDirOutput->second;
      }

      ++itDirOutput;
    }
  }

  DictCoverage dictMerge;
public:
  explicit MergeRunnerV2()
  {}

  void merge(const std::string& mergedFile, const std::string& outputFile) override
  {
    dictMerge = makeDictionary(mergedFile);
    DictCoverage dictOutput = makeDictionary(outputFile);

    merge(dictOutput);
  }

  std::unique_ptr<CoverageResult> read( const std::filesystem::path& path ) const override
  {
    auto result = std::make_unique<Result>();
    result->_dict = makeDictionary( path.string() );
    return result;
  }

  void saveResultToStream(std::ostream& outputStream) override
  {
    FileCoverageV2::writeHeader(outputStream);

    for (const auto& directories : dictMerge)
    {
      const auto& dirName = directories.first;
      if (!dirName.empty())
      {
        FileCoverageV2::openDirectory(outputStream, directories.second._isSolutionFolder, dirName);
      }
      for (const auto& cover : directories.second._coverages)
      {
        cover.second.write(cover.first, outputStream);
      }
      if (!dirName.empty())
      {
        FileCoverageV2::closeDirectory(outputStream);
      }
    }

    FileCoverageV2::writeFooter(outputStream);
  }
};