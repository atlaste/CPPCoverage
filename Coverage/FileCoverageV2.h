#pragma once

#include "FileLineInfo.h"

#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

struct FileCoverageV2
{
  static const uint16_t maskCount = 0x3FFF;		///< Count access of this line
  static const uint16_t maskIsCode = 0x8000;
  static const uint16_t maskIsPartial = 0x4000;

  using LineArray = std::vector<uint16_t>;
  LineArray _code;
  size_t _nbLinesFile = 0;
  size_t _nbLinesCode = 0;
  size_t _nbLinesCovered = 0;
  std::string md5Code;

  FileCoverageV2(size_t nbLines = 0);

  LineArray::value_type encodeLine(bool isCode, const FileLineInfo& line);

  /// <summary>
  /// Compute from scratch the line stats.
  /// Warning: Nb code lines can variate too if template (don't produce code line if not used)
  ///          Maybe compilation option are badly choose by user ?
  /// </summary>
  void updateStats();
  bool merge(const FileCoverageV2& other);

  static void writeHeader(std::ostream& ofs);
  static void openDirectory(std::ostream& ofs, const bool isSolutionPath, const std::filesystem::path& aDir);
  static void closeDirectory(std::ostream& ofs);
  static void writeFooter(std::ostream& ofs);
  void write(const std::string& filepath, std::ostream& ofs) const;
};