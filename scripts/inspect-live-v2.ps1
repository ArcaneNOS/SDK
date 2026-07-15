param(
    [Parameter(Mandatory = $true)]
    [int]$ProcessId,

    [Parameter(Mandatory = $true)]
    [string]$OutputDirectory
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = [Security.Principal.WindowsPrincipal]::new($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'The live inspection helper must run elevated.'
}

New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
$process = Get-Process -Id $ProcessId -ErrorAction Stop
$cim = Get-CimInstance Win32_Process -Filter "ProcessId = $ProcessId"

$nativeSource = @'
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.IO;
using System.Runtime.InteropServices;

public static class ArcaneLiveInspection
{
    private const uint TH32CS_SNAPMODULE = 0x00000008;
    private const uint TH32CS_SNAPMODULE32 = 0x00000010;
    private const uint PROCESS_VM_READ = 0x0010;
    private const uint PROCESS_DUP_HANDLE = 0x0040;
    private const uint PROCESS_QUERY_INFORMATION = 0x0400;
    private const uint MINI_DUMP_FLAGS = 0x00001826;
    private static readonly IntPtr InvalidHandle = new IntPtr(-1);

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct MODULEENTRY32
    {
        public uint dwSize;
        public uint th32ModuleID;
        public uint th32ProcessID;
        public uint GlblcntUsage;
        public uint ProccntUsage;
        public IntPtr modBaseAddr;
        public uint modBaseSize;
        public IntPtr hModule;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 256)] public string szModule;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)] public string szExePath;
    }

    public sealed class ModuleInfo
    {
        public string Name { get; set; }
        public string Path { get; set; }
        public long BaseAddress { get; set; }
        public uint Size { get; set; }
    }

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr CreateToolhelp32Snapshot(uint flags, uint processId);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool Module32FirstW(IntPtr snapshot, ref MODULEENTRY32 entry);

    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool Module32NextW(IntPtr snapshot, ref MODULEENTRY32 entry);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenProcess(uint access, bool inheritHandle, uint processId);

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr handle);

    [DllImport("dbghelp.dll", SetLastError = true)]
    private static extern bool MiniDumpWriteDump(
        IntPtr process,
        uint processId,
        IntPtr file,
        uint dumpType,
        IntPtr exceptionParam,
        IntPtr userStreamParam,
        IntPtr callbackParam);

    public static ModuleInfo[] EnumerateWow64Modules(int processId)
    {
        IntPtr snapshot = CreateToolhelp32Snapshot(
            TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32,
            (uint)processId);
        if (snapshot == InvalidHandle)
            throw new Win32Exception(Marshal.GetLastWin32Error(), "CreateToolhelp32Snapshot failed");

        try
        {
            var modules = new List<ModuleInfo>();
            var entry = new MODULEENTRY32();
            entry.dwSize = (uint)Marshal.SizeOf(typeof(MODULEENTRY32));
            if (!Module32FirstW(snapshot, ref entry))
                throw new Win32Exception(Marshal.GetLastWin32Error(), "Module32FirstW failed");
            do
            {
                modules.Add(new ModuleInfo {
                    Name = entry.szModule,
                    Path = entry.szExePath,
                    BaseAddress = entry.modBaseAddr.ToInt64(),
                    Size = entry.modBaseSize
                });
                entry.dwSize = (uint)Marshal.SizeOf(typeof(MODULEENTRY32));
            }
            while (Module32NextW(snapshot, ref entry));
            return modules.ToArray();
        }
        finally
        {
            CloseHandle(snapshot);
        }
    }

    public static void WriteFullDump(int processId, string path)
    {
        IntPtr process = OpenProcess(
            PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_DUP_HANDLE,
            false,
            (uint)processId);
        if (process == IntPtr.Zero)
            throw new Win32Exception(Marshal.GetLastWin32Error(), "OpenProcess failed");
        try
        {
            using (var stream = new FileStream(path, FileMode.Create, FileAccess.ReadWrite, FileShare.None))
            {
                if (!MiniDumpWriteDump(
                    process,
                    (uint)processId,
                    stream.SafeFileHandle.DangerousGetHandle(),
                    MINI_DUMP_FLAGS,
                    IntPtr.Zero,
                    IntPtr.Zero,
                    IntPtr.Zero))
                    throw new Win32Exception(Marshal.GetLastWin32Error(), "MiniDumpWriteDump failed");
            }
        }
        finally
        {
            CloseHandle(process);
        }
    }
}
'@
Add-Type -TypeDefinition $nativeSource -Language CSharp

$modules = @(
    foreach ($module in [ArcaneLiveInspection]::EnumerateWow64Modules($ProcessId)) {
        $version = $null
        if (Test-Path -LiteralPath $module.Path -PathType Leaf) {
            $version = [Diagnostics.FileVersionInfo]::GetVersionInfo($module.Path).FileVersion
        }
        [ordered]@{
            name = $module.Name
            path = $module.Path
            base_address = ('0x{0:X8}' -f $module.BaseAddress)
            memory_size = $module.Size
            file_version = $version
        }
    }
)

$hostProcesses = @(
    Get-CimInstance Win32_Process |
        Where-Object { $_.Name -ieq 'arcane-sdk-host.exe' } |
        ForEach-Object {
            [ordered]@{
                process_id = $_.ProcessId
                executable_path = $_.ExecutablePath
                command_line = $_.CommandLine
            }
        }
)

$report = [ordered]@{
    captured_at = (Get-Date).ToString('o')
    elevated_user = $identity.Name
    process = [ordered]@{
        process_id = $ProcessId
        name = $process.ProcessName
        window_title = $process.MainWindowTitle
        executable_path = $cim.ExecutablePath
        command_line = $cim.CommandLine
        start_time = $process.StartTime.ToString('o')
        working_set = $process.WorkingSet64
        thread_count = $process.Threads.Count
    }
    sdk = [ordered]@{
        loader_modules = @($modules | Where-Object { $_.name -ieq 'EWSF.EWS' })
        agent_modules = @($modules | Where-Object { $_.name -ieq 'arcane_sdk_dll.dll' })
        host_processes = $hostProcesses
    }
    modules = $modules
}

$reportPath = Join-Path $OutputDirectory 'live-process-report.json'
[IO.File]::WriteAllText(
    $reportPath,
    ($report | ConvertTo-Json -Depth 8),
    [Text.UTF8Encoding]::new($false))

$dumpPath = Join-Path $OutputDirectory ("Arcane-{0}-full.dmp" -f $ProcessId)
[ArcaneLiveInspection]::WriteFullDump($ProcessId, $dumpPath)
if (-not (Test-Path -LiteralPath $dumpPath -PathType Leaf)) {
    throw "MiniDump did not create $dumpPath."
}

$result = [ordered]@{
    success = $true
    dump_path = $dumpPath
    dump_size = (Get-Item -LiteralPath $dumpPath).Length
    dump_sha256 = (Get-FileHash -LiteralPath $dumpPath -Algorithm SHA256).Hash
    report_path = $reportPath
}
$resultPath = Join-Path $OutputDirectory 'result.json'
[IO.File]::WriteAllText(
    $resultPath,
    ($result | ConvertTo-Json -Depth 4),
    [Text.UTF8Encoding]::new($false))
