using EnvDTE;
using NubiloSoft.CoverageExt.Data;
using NubiloSoft.CoverageExt.Loggers;
using System;

namespace NubiloSoft.CoverageExt.Native
{
    public class NativeV2ReportManager : NativeReportManager
    {
        public NativeV2ReportManager(DTE dte) : base(dte)
        { }

        public override bool IsValid(Settings instance)
        {
            return !instance.UseOpenCppCoverageRunner
              && instance.Format == CoverageFormat.NativeV2;
        }

        public override ICoverageData Load(string filename, string solutionPath)
        {
            Microsoft.VisualStudio.Shell.ThreadHelper.ThrowIfNotOnUIThread();

            ICoverageData report = null;
            if (filename != null)
            {
                try
                {
                    report = new Native.NativeV2Data();
                    report.Parsing(filename, solutionPath);
                }
                catch (Exception e)
                {
                    Logger.Info("Error loading coverage report: {0}", e.Message);
                }
            }
            return report;
        }
    }
}
