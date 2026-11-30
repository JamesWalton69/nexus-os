# Build initrd.tar from ./initrd directory contents
$ErrorActionPreference = "Stop"
$base = (Get-Location).Path
Get-ChildItem -Recurse -File | ForEach-Object {
    $rel = $_.FullName.Substring($base.Length + 1).Replace('\', '/')
    $len = $_.Length
    $bytes = [System.IO.File]::ReadAllBytes($_.FullName)
    $padLen = (512 - ($len % 512)) % 512
    $total = 512 + $len + $padLen
    $out = New-Object byte[] $total

    # ustar header (100 name, 8 mode, 8 uid, 8 gid, 12 size, 12 mtime,
    #            8 chksum, 1 type, 100 link, 6 magic, 2 version, 32 uname,
    #            32 gname, 8 devmajor, 8 devminor, 155 prefix, 12 pad)
    $nameBytes = [System.Text.Encoding]::ASCII.GetBytes($rel)
    [Array]::Copy($nameBytes, 0, $out, 0, [Math]::Min(100, $nameBytes.Length))

    $oct = "0000000{0}" -f ('{0:o}' -f 0o644)
    $mode = [System.Text.Encoding]::ASCII.GetBytes($oct.Substring($oct.Length - 8))
    [Array]::Copy($mode, 0, $out, 100, 8)

    $uid = [System.Text.Encoding]::ASCII.GetBytes("0000000")
    [Array]::Copy($uid, 0, $out, 108, 8)
    [Array]::Copy($uid, 0, $out, 116, 8)

    $sizeOct = ('{0:x}' -f $len)
    $sizeOct = $sizeOct.PadLeft(11, '0') + " "
    $sizeB = [System.Text.Encoding]::ASCII.GetBytes($sizeOct)
    [Array]::Copy($sizeB, 0, $out, 124, 12)

    $mtimeOct = ('{0:x}' -f 0x60000000).PadLeft(11, '0') + " "
    $mtB = [System.Text.Encoding]::ASCII.GetBytes($mtimeOct)
    [Array]::Copy($mtB, 0, $out, 136, 12)

    $zero8 = New-Object byte[] 8
    [Array]::Copy($zero8, 0, $out, 144, 8)  # chksum placeholder

    $out[156] = 0x30  # typeflag '0'

    $magic = [System.Text.Encoding]::ASCII.GetBytes("ustar")
    [Array]::Copy($magic, 0, $out, 257, 5)
    $out[262] = 0x00
    $out[263] = 0x20
    $out[264] = 0x00
    $out[265] = 0x00

    $uname = [System.Text.Encoding]::ASCII.GetBytes("nexus")
    [Array]::Copy($uname, 0, $out, 265, 5)
    $gname = [System.Text.Encoding]::ASCII.GetBytes("nexus")
    [Array]::Copy($gname, 0, $out, 297, 5)

    # checksum: sum of header bytes as ASCII digits
    $sum = 0
    for ($i = 0; $i -lt 512; $i++) { $sum += $out[$i] }
    $chk = ('{0:x}' -f $sum).PadLeft(6, '0') + "`0 "
    $chkB = [System.Text.Encoding]::ASCII.GetBytes($chk)
    [Array]::Copy($chkB, 0, $out, 148, 8)

    [Array]::Copy($bytes, 0, $out, 512, $len)
    $out | Set-Content -Encoding Byte -Path ("C:\Coding\Projects\omniverse\nexus\initrd\" + $_.Name + ".blob")
}
