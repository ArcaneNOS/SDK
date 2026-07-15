param(
    [Parameter(Mandatory = $true)] [int]$ProcessId,
    [Parameter(Mandatory = $true)] [UInt64]$AgentBase,
    [Parameter(Mandatory = $true)] [string]$OutputPath
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = [Security.Principal.WindowsPrincipal]::new($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw 'The live state reader must run elevated.'
}

$nativeSource = @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;

public static class ArcaneLiveStateReader
{
    private const uint PROCESS_VM_READ = 0x0010;
    private const uint PROCESS_DUP_HANDLE = 0x0040;
    private const uint PROCESS_QUERY_INFORMATION = 0x0400;
    private const uint DUPLICATE_SAME_ACCESS = 0x00000002;

    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenProcess(uint access, bool inherit, uint processId);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool ReadProcessMemory(
        IntPtr process, IntPtr address, byte[] buffer, UIntPtr size, out UIntPtr read);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool DuplicateHandle(
        IntPtr sourceProcess, IntPtr sourceHandle, IntPtr targetProcess,
        out IntPtr targetHandle, uint access, bool inherit, uint options);
    [DllImport("kernel32.dll")]
    private static extern IntPtr GetCurrentProcess();
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool GetExitCodeThread(IntPtr thread, out uint exitCode);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr handle);

    public static byte[] Read(int processId, long address, int count)
    {
        IntPtr process = OpenProcess(
            PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_DUP_HANDLE,
            false, (uint)processId);
        if (process == IntPtr.Zero)
            throw new Win32Exception(Marshal.GetLastWin32Error(), "OpenProcess failed");
        try
        {
            var bytes = new byte[count];
            UIntPtr read;
            if (!ReadProcessMemory(
                    process, new IntPtr(address), bytes, new UIntPtr((uint)count), out read) ||
                read.ToUInt64() != (ulong)count)
                throw new Win32Exception(Marshal.GetLastWin32Error(), "ReadProcessMemory failed");
            return bytes;
        }
        finally { CloseHandle(process); }
    }

    public static uint GetRemoteThreadExitCode(int processId, uint remoteHandle)
    {
        IntPtr process = OpenProcess(
            PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_DUP_HANDLE,
            false, (uint)processId);
        if (process == IntPtr.Zero)
            throw new Win32Exception(Marshal.GetLastWin32Error(), "OpenProcess failed");
        try
        {
            IntPtr localThread;
            if (!DuplicateHandle(
                    process, new IntPtr((long)remoteHandle), GetCurrentProcess(),
                    out localThread, 0, false, DUPLICATE_SAME_ACCESS))
                throw new Win32Exception(Marshal.GetLastWin32Error(), "DuplicateHandle failed");
            try
            {
                uint exitCode;
                if (!GetExitCodeThread(localThread, out exitCode))
                    throw new Win32Exception(Marshal.GetLastWin32Error(), "GetExitCodeThread failed");
                return exitCode;
            }
            finally { CloseHandle(localThread); }
        }
        finally { CloseHandle(process); }
    }
}
'@
Add-Type -TypeDefinition $nativeSource -Language CSharp

function Read-LiveBytes([UInt64]$Address, [int]$Count) {
    return [ArcaneLiveStateReader]::Read($ProcessId, [int64]$Address, $Count)
}

$stateBytes = Read-LiveBytes ($AgentBase + 0x003B8680) 4
$threadBytes = Read-LiveBytes ($AgentBase + 0x003B8640) 4
$state = [BitConverter]::ToInt32($stateBytes, 0)
$threadHandle = [BitConverter]::ToUInt32($threadBytes, 0)
$threadExitCode = if ($threadHandle -ne 0 -and $threadHandle -ne [uint32]::MaxValue) {
    [ArcaneLiveStateReader]::GetRemoteThreadExitCode($ProcessId, $threadHandle)
} else {
    $null
}

$probeAddresses = [ordered]@{
    specialist_refresh_call = [UInt64]0x00722346
    minimap_refresh_call = [UInt64]0x006F10F2
    connection_close_hook = [UInt64]0x004DAD10
}
$probes = [ordered]@{}
foreach ($entry in $probeAddresses.GetEnumerator()) {
    $bytes = Read-LiveBytes $entry.Value 10
    $probes[$entry.Key] = ($bytes | ForEach-Object { $_.ToString('X2') }) -join ' '
}

$stateNames = @('dormant', 'starting', 'active', 'degraded', 'stopping', 'stopped')
$result = [ordered]@{
    captured_at = (Get-Date).ToString('o')
    process_id = $ProcessId
    agent_base = ('0x{0:X8}' -f $AgentBase)
    runtime_state_value = $state
    runtime_state = if ($state -ge 0 -and $state -lt $stateNames.Count) { $stateNames[$state] } else { 'unknown' }
    remote_thread_handle = ('0x{0:X8}' -f $threadHandle)
    thread_exit_code = $threadExitCode
    probes = $probes
}
[IO.File]::WriteAllText(
    $OutputPath,
    ($result | ConvertTo-Json -Depth 5),
    [Text.UTF8Encoding]::new($false))
