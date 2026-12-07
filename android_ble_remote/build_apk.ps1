param(
    [string]$JdkBin,
    [string]$BuildTools,
    [string]$AndroidJar,
    [string]$DebugKeystore = (Join-Path $env:USERPROFILE ".android\debug.keystore")
)

$ErrorActionPreference = "Stop"

if (-not $JdkBin) {
    if ($env:JAVA_HOME) {
        $JdkBin = Join-Path $env:JAVA_HOME "bin"
    } else {
        $javacOnPath = Get-Command javac.exe -CommandType Application -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if (-not $javacOnPath) {
            throw "JDK 17 not found. Set JAVA_HOME to your JDK folder or pass -JdkBin."
        }
        $JdkBin = Split-Path -Parent $javacOnPath.Source
    }
}

if (-not $BuildTools -or -not $AndroidJar) {
    $sdkRoot = $env:ANDROID_HOME
    if (-not $sdkRoot) { $sdkRoot = $env:ANDROID_SDK_ROOT }
    if (-not $sdkRoot) { $sdkRoot = Join-Path $env:LOCALAPPDATA "Android\Sdk" }

    if (-not $BuildTools) {
        $BuildTools = Join-Path $sdkRoot "build-tools\35.0.0"
    }
    if (-not $AndroidJar) {
        $AndroidJar = Join-Path $sdkRoot "platforms\android-35\android.jar"
    }
}

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$appRoot = Join-Path $scriptDir "app\src\main"
$outApk = Join-Path $scriptDir "SmartHome_BLE_Remote_Pixel6.apk"

$aapt2 = Join-Path $BuildTools "aapt2.exe"
$zipalign = Join-Path $BuildTools "zipalign.exe"
$d8Jar = Join-Path $BuildTools "lib\d8.jar"
$apksignerJar = Join-Path $BuildTools "lib\apksigner.jar"

$java = Join-Path $JdkBin "java.exe"
$javac = Join-Path $JdkBin "javac.exe"
$jar = Join-Path $JdkBin "jar.exe"
$keytool = Join-Path $JdkBin "keytool.exe"

foreach ($tool in @($aapt2, $zipalign, $d8Jar, $apksignerJar, $AndroidJar, $java, $javac, $jar, $keytool)) {
    if (-not (Test-Path -LiteralPath $tool -PathType Leaf)) {
        throw "Required tool or SDK file not found: $tool. Check the JDK 17 and Android SDK 35 paths."
    }
}

# Use a unique staging directory so concurrent builds cannot remove each other's files.
$stageParent = (Resolve-Path -LiteralPath $env:TEMP).ProviderPath
$stage = Join-Path $stageParent ("smarthome_ble_apk_" + [Guid]::NewGuid().ToString("N"))

$stageSrc = Join-Path $stage "src"
$stageRes = Join-Path $stage "res"
$stageGen = Join-Path $stage "gen"
$stageClasses = Join-Path $stage "classes"
$stageDex = Join-Path $stage "dex"
$stageBin = Join-Path $stage "bin"

foreach ($d in @($stageSrc, $stageRes, $stageGen, $stageClasses, $stageDex, $stageBin)) {
    New-Item -ItemType Directory -Path $d -Force | Out-Null
}

try {
    Copy-Item (Join-Path $appRoot "AndroidManifest.xml") (Join-Path $stage "AndroidManifest.xml") -Force
    Copy-Item (Join-Path $appRoot "res\*") $stageRes -Recurse -Force
    Copy-Item (Join-Path $appRoot "java\*") $stageSrc -Recurse -Force

    $compiledZip = Join-Path $stageBin "compiled_res.zip"
    $unalignedApk = Join-Path $stageBin "unaligned.apk"
    $alignedApk = Join-Path $stageBin "aligned.apk"
    $signedApk = Join-Path $stageBin "signed.apk"
    $classesJar = Join-Path $stageBin "classes.jar"

    Write-Host "[1/7] Compiling Android resources with aapt2..."
    & $aapt2 compile --dir $stageRes -o $compiledZip
    if ($LASTEXITCODE -ne 0) { throw "aapt2 compile failed ($LASTEXITCODE)" }

    Write-Host "[2/7] Linking resources and manifest (minSdk=26, targetSdk=34)..."
    & $aapt2 link `
        -o $unalignedApk `
        -I $AndroidJar `
        --manifest (Join-Path $stage "AndroidManifest.xml") `
        --java $stageGen `
        --min-sdk-version 26 `
        --target-sdk-version 34 `
        --version-code 3 `
        --version-name "1.1.1" `
        $compiledZip
    if ($LASTEXITCODE -ne 0) { throw "aapt2 link failed ($LASTEXITCODE)" }

    Write-Host "[3/7] Compiling Java sources with JDK 17 (target Java 11)..."
    $javaFiles = @(Get-ChildItem -Path $stageSrc, $stageGen -Recurse -Filter "*.java" | ForEach-Object { $_.FullName })
    & $javac `
        -encoding UTF-8 `
        -source 11 `
        -target 11 `
        -Xlint:-options `
        -classpath $AndroidJar `
        -d $stageClasses `
        @javaFiles
    if ($LASTEXITCODE -ne 0) { throw "javac failed ($LASTEXITCODE)" }

    Write-Host "[4/7] Converting bytecode to classes.dex with D8..."
    & $jar cf $classesJar -C $stageClasses .
    if ($LASTEXITCODE -ne 0) { throw "jar cf failed ($LASTEXITCODE)" }

    & $java -cp $d8Jar com.android.tools.r8.D8 `
        --release `
        --min-api 26 `
        --lib $AndroidJar `
        --output $stageDex `
        $classesJar
    if ($LASTEXITCODE -ne 0) { throw "D8 failed ($LASTEXITCODE)" }

    Write-Host "[5/7] Packaging classes.dex and running zipalign..."
    & $jar uf $unalignedApk -C $stageDex classes.dex
    if ($LASTEXITCODE -ne 0) { throw "jar uf failed ($LASTEXITCODE)" }

    & $zipalign -f -p 4 $unalignedApk $alignedApk
    if ($LASTEXITCODE -ne 0) { throw "zipalign failed ($LASTEXITCODE)" }

    Write-Host "[6/7] Signing APK with the Android debug keystore..."
    if (-not (Test-Path -LiteralPath $DebugKeystore -PathType Leaf)) {
        $DebugKeystore = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($DebugKeystore)
        New-Item -ItemType Directory -Path (Split-Path -Parent $DebugKeystore) -Force | Out-Null
        $prevEap = $ErrorActionPreference
        $ErrorActionPreference = "Continue"
        & $keytool -genkeypair `
            -noprompt `
            -keystore $DebugKeystore `
            -storepass android `
            -keypass android `
            -alias androiddebugkey `
            -keyalg RSA `
            -keysize 2048 `
            -validity 10000 `
            -dname "CN=Android Debug,O=Android,C=US"
        $keytoolExit = $LASTEXITCODE
        $ErrorActionPreference = $prevEap
        if ($keytoolExit -ne 0) { throw "keytool failed ($keytoolExit)" }
    }

    & $java -jar $apksignerJar sign `
        --ks $DebugKeystore `
        --ks-pass pass:android `
        --ks-key-alias androiddebugkey `
        --key-pass pass:android `
        --out $signedApk `
        $alignedApk
    if ($LASTEXITCODE -ne 0) { throw "apksigner sign failed ($LASTEXITCODE)" }

    Write-Host "[7/7] Verifying APK signature..."
    & $java -jar $apksignerJar verify --verbose $signedApk
    if ($LASTEXITCODE -ne 0) { throw "apksigner verify failed ($LASTEXITCODE)" }

    Copy-Item $signedApk $outApk -Force
    Write-Host "`nSUCCESS: Built APK -> $outApk"
} finally {
    if (Test-Path -LiteralPath $stage -PathType Container) {
        $resolvedStage = (Resolve-Path -LiteralPath $stage).ProviderPath
        if ($resolvedStage -eq $stage -and (Split-Path -Parent $resolvedStage) -eq $stageParent) {
            Remove-Item -LiteralPath $resolvedStage -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}
