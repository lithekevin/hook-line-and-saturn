# Run the packaged game in a real window on a separate, invisible desktop, so that window modes can be tested
# without anything showing up on the screen. Usage:
#   powershell -ExecutionPolicy Bypass -File Tools\window.ps1 -Script title1 -Name win1 [-Extra "-windowed -ResX=1280 -ResY=720"] [-Seconds 60]
# -CloseAfter 20 closes the window after 20 seconds, the way the X in its corner does.
# -Click "6:333,645;9:1992,407" sends Windows' own click messages: after 6 seconds at pixel 333,645 of the window, and so on.
# -Copy takes another copy of the game, for example one that was just unpacked, and -Saves another folder for its planets (Saved_<Saves>).
# Prints the windows of the game whenever they change. Pictures and script.txt end up in Saved\Pack\<Name>
param([string]$Script = 'title1', [string]$Name = 'win1', [string]$Extra = '', [int]$Seconds = 60, [string]$Conf = 'Shipping', [int]$CloseAfter = 0, [string]$Click = '', [string]$Copy = '', [string]$Saves = 'Test')
$root = Split-Path -Parent $PSScriptRoot
$out = Join-Path $root "Saved\Pack\$Name"
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem $out -File | Where-Object { $_.Extension -in '.png', '.txt' } | Remove-Item -Force -Confirm:$false
$file = if ($Conf -eq 'Shipping') { 'HookLineSaturn-Win64-Shipping.exe' } else { 'HookLineSaturn.exe' }
$exe = if ($Conf -eq 'Release') { Join-Path $root "dist\Hook Line and Saturn\HookLineSaturn\Binaries\Win64\HookLineSaturn-Win64-Shipping.exe" } else { Join-Path $root "dist\$Conf\Windows\HookLineSaturn\Binaries\Win64\$file" }
if ($Copy) { $exe = $Copy }

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
public static class HiddenDesktop {
	[StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] struct STARTUPINFO { public int cb; public string r1, lpDesktop, lpTitle; public int x, y, cx, cy, ccx, ccy, fill, flags; public short show, r2; public IntPtr r3, i, o, e; }
	[StructLayout(LayoutKind.Sequential)] struct PROCESS_INFORMATION { public IntPtr hProcess, hThread; public int pid, tid; }
	[StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
	delegate bool EnumProc(IntPtr h, IntPtr p);
	[DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateDesktopW(string name, IntPtr dev, IntPtr mode, int flags, uint access, IntPtr sec);
	[DllImport("user32.dll")] static extern bool CloseDesktop(IntPtr h);
	[DllImport("user32.dll")] static extern bool EnumDesktopWindows(IntPtr desk, EnumProc f, IntPtr p);
	[DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
	[DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
	[DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
	[DllImport("user32.dll")] static extern int GetWindowLongW(IntPtr h, int i);
	[DllImport("user32.dll")] static extern int GetWindowThreadProcessId(IntPtr h, out int pid);
	[DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern bool CreateProcessW(string app, StringBuilder cmd, IntPtr a, IntPtr b, bool inherit, uint flags, IntPtr env, string dir, ref STARTUPINFO si, out PROCESS_INFORMATION pi);
	[DllImport("kernel32.dll")] static extern bool TerminateProcess(IntPtr h, uint code);
	[DllImport("kernel32.dll")] static extern uint WaitForSingleObject(IntPtr h, uint ms);
	[DllImport("kernel32.dll")] static extern bool GetExitCodeProcess(IntPtr h, out uint code);
	[DllImport("user32.dll")] static extern bool SetProcessDPIAware();
	static IntPtr desk; static PROCESS_INFORMATION pi;
	public static int Start(string exe, string args) {
		SetProcessDPIAware();
		desk = CreateDesktopW("SatTest", IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero);
		if (desk == IntPtr.Zero) throw new Exception("no desktop: " + Marshal.GetLastWin32Error());
		var si = new STARTUPINFO(); si.cb = Marshal.SizeOf(typeof(STARTUPINFO)); si.lpDesktop = "SatTest";
		if (!CreateProcessW(exe, new StringBuilder("\"" + exe + "\" " + args), IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, null, ref si, out pi)) throw new Exception("cannot start: " + Marshal.GetLastWin32Error());
		return pi.pid;
	}
	public static bool Running(int ms) { return WaitForSingleObject(pi.hProcess, (uint)ms) != 0; }
	public static int Finish(bool kill) { if (kill) { TerminateProcess(pi.hProcess, 99); WaitForSingleObject(pi.hProcess, 5000); } uint c; GetExitCodeProcess(pi.hProcess, out c); CloseDesktop(desk); return (int)c; }
	[DllImport("user32.dll")] static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
	public static int CloseWindow() {
		int n = 0;
		EnumDesktopWindows(desk, (h, p) => { int pid; GetWindowThreadProcessId(h, out pid); RECT r; GetWindowRect(h, out r); if (pid == pi.pid && IsWindowVisible(h) && r.R - r.L > 100) { PostMessageW(h, 0x10, IntPtr.Zero, IntPtr.Zero); n++; } return true; }, IntPtr.Zero);
		return n;
	}
	static void Send(IntPtr h, uint m, int w, int x, int y) { PostMessageW(h, m, (IntPtr)w, (IntPtr)((y << 16) | (x & 0xffff))); }
	public static int Click(int x, int y) {
		int n = 0;
		EnumDesktopWindows(desk, (h, p) => { int pid; GetWindowThreadProcessId(h, out pid); RECT r; GetWindowRect(h, out r); if (pid == pi.pid && IsWindowVisible(h) && r.R - r.L > 100) { Send(h, 0x201, 1, x, y); Send(h, 0x202, 0, x, y); n++; } return true; }, IntPtr.Zero);
		return n;
	}
	public static string[] Windows() {
		var l = new List<string>();
		EnumDesktopWindows(desk, (h, p) => { int pid; GetWindowThreadProcessId(h, out pid); if (IsWindowVisible(h)) { var s = new StringBuilder(200); GetWindowTextW(h, s, 200); RECT r; GetWindowRect(h, out r);
			l.Add(string.Format("'{0}' at {1},{2} size {3}x{4} style {5:X8}{6}", s, r.L, r.T, r.R - r.L, r.B - r.T, GetWindowLongW(h, -16), pid == pi.pid ? "" : " (process " + pid + ")")); } return true; }, IntPtr.Zero);
		return l.ToArray();
	}
}
'@
$arguments = "-nosteam -nosound -saveddirsuffix=$Saves `"-satscript=$root\Tools\scripts\$Script.txt`" `"-satout=$out`" $Extra"
$id = [HiddenDesktop]::Start($exe, $arguments)
"started process $id"
$last = ''
for ($t = 0; $t -lt $Seconds; $t += 1) {
	if (-not [HiddenDesktop]::Running(1000)) { break }
	if ($CloseAfter -gt 0 -and $t -eq $CloseAfter) { "closing $([HiddenDesktop]::CloseWindow()) window(s) after $t s" }
	foreach ($c in ($Click -split ';' | Where-Object { $_ })) { $at, $where = $c -split ':'; if ([int]$at -eq $t) { $x, $y = $where -split ','; "clicking $x,$y in $([HiddenDesktop]::Click([int]$x, [int]$y)) window(s) after $t s" } }
	$now = ([HiddenDesktop]::Windows() | Sort-Object) -join "`n"
	if ($now -ne $last) { "after $($t + 1) s:"; $now; $last = $now }
}
$kill = $t -ge $Seconds
$code = [HiddenDesktop]::Finish($kill)
"exit code $code after about $t s$(if ($kill) { ' (stopped)' })"
if (Test-Path "$out\script.txt") { Get-Content "$out\script.txt" -TotalCount 60 | ForEach-Object { $_.Substring(0, [Math]::Min(230, $_.Length)) } }
