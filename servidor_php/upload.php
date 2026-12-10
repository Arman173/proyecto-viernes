<?php
/**
 * upload.php
 * Controlador de entrada para recibir el archivo .wav desde el ESP32-S3,
 * transcribirlo con Groq, detectar el comando, generar la voz con Piper y hacer streaming PCM con cabeceras limpias.
 */

// Desactivar límite de tiempo para streams de audio
set_time_limit(0);
ini_set('output_buffering', 'off');
ini_set('zlib.output_compression', '0');

error_reporting(E_ALL);
ini_set('display_errors', '0'); // Desactivar en producción para no corromper el stream binario

$GLOBALS['respuesta_enviada'] = false;

function responderJson($codigoHttp, $status, $texto = '', $error = '', $comando = '') {
    $GLOBALS['respuesta_enviada'] = true;
    http_response_code($codigoHttp);
    header('Content-Type: application/json; charset=utf-8');
    echo json_encode(array(
        'status'  => $status,
        'command' => $comando,
        'text'    => $texto,
        'error'   => $error
    ), JSON_UNESCAPED_UNICODE);
    exit;
}

// Capturar errores fatales
register_shutdown_function(function () {
    if (!empty($GLOBALS['respuesta_enviada'])) {
        return;
    }
    $err = error_get_last();
    if ($err !== null && in_array($err['type'], array(E_ERROR, E_PARSE, E_CORE_ERROR, E_COMPILE_ERROR, E_USER_ERROR), true)) {
        http_response_code(500);
        header('Content-Type: application/json; charset=utf-8');
        echo json_encode(array(
            'status'  => 'error',
            'command' => 'error',
            'text'    => '',
            'error'   => 'PHP Fatal: ' . $err['message'] . ' en ' . basename($err['file']) . ':' . $err['line']
        ), JSON_UNESCAPED_UNICODE);
    }
});

if (!file_exists(__DIR__ . '/config.php') || !file_exists(__DIR__ . '/GroqTranscriber.php')) {
    responderJson(500, 'error', '', 'Faltan archivos de configuracion o dependencias en el servidor');
}

$config = require __DIR__ . '/config.php';
require_once __DIR__ . '/GroqTranscriber.php';

function guardarCopiaWav($rutaTemporal, $uploadDir) {
    if (!is_dir($uploadDir)) {
        @mkdir($uploadDir, 0755, true);
    }
    $filename = 'audio_' . date('Ymd_His') . '_' . uniqid() . '.wav';
    $destino  = rtrim($uploadDir, '/\\') . DIRECTORY_SEPARATOR . $filename;
    @copy($rutaTemporal, $destino);
    return $destino;
}

// 1. Validar método HTTP y archivo
if ($_SERVER['REQUEST_METHOD'] !== 'POST' || !isset($_FILES['audio'])) {
    responderJson(400, 'error', '', 'Peticion invalida o falta el archivo de audio.');
}

$file = $_FILES['audio'];
if ($file['error'] !== UPLOAD_ERR_OK) {
    responderJson(400, 'error', '', 'Error al subir archivo de audio.');
}

$rutaAudioParaTranscribir = guardarCopiaWav($file['tmp_name'], $config['storage']['upload_dir']);
// $rutaAudioParaTranscribir = '/home/armando/htdocs/piper/prueba.wav';

// 2. Transcribir con Groq
$transcriber = new GroqTranscriber($config['groq']);
$resultado   = $transcriber->transcribir($rutaAudioParaTranscribir, $file['name']);

if (!$resultado['success']) {
    responderJson(502, 'error', '', $resultado['error']);
}

$textoUsuario = trim($resultado['text']);
$textoLimpio  = mb_strtolower($textoUsuario, 'UTF-8');

// 3. Lógica de Comandos (Migrada y adaptada al backend)
$comando        = 'desconocido';
$textoParaAudio = "Comando no reconocido.";

if (strpos($textoLimpio, 'prende') !== false && strpos($textoLimpio, 'led') !== false) {
    $comando = 'encender';
    $textoParaAudio = "Encendiendo LED virtual.";
} elseif (strpos($textoLimpio, 'apaga') !== false && strpos($textoLimpio, 'led') !== false) {
    $comando = 'apagar';
    $textoParaAudio = "Apagando LED virtual.";
} elseif (strpos($textoLimpio, 'saluda') !== false || strpos($textoLimpio, 'hola') !== false) {
    $comando = 'saludo';
    $textoParaAudio = "¡Hola! Soy Viernes, tu asistente inteligente.";
} elseif (strpos($textoLimpio, 'tiempo') !== false || strpos($textoLimpio, 'hora') !== false) {
    $comando = 'tiempo';
    date_default_timezone_set('America/Merida');
    $horaActual = date('H:i');
    $textoParaAudio = "Son las " . $horaActual . " horas.";
} elseif (strpos($textoLimpio, 'clima') !== false) {
    $comando = 'clima';
    $urlClima = "https://api.open-meteo.com/v1/forecast?latitude=20.9753&longitude=-89.6169&current_weather=true";
    $jsonClima = @file_get_contents($urlClima);
    $tempStr = "";
    if ($jsonClima) {
        $dataClima = json_decode($jsonClima, true);
        if (isset($dataClima['current_weather']['temperature'])) {
            $tempStr = " La temperatura actual en Mérida es de " . $dataClima['current_weather']['temperature'] . " grados.";
        }
    }
    $textoParaAudio = "Consultando el clima." . $tempStr;
} else {
    $comando = 'desconocido';
    $textoParaAudio = "No entendí el comando.";
}

// 4. Configurar Cabeceras HTTP limpias para metadatos y streaming PCM hacia el ESP32-S3
$GLOBALS['respuesta_enviada'] = true;
http_response_code(200);
header('Content-Type: audio/x-raw');
header('status: success');
header('command: ' . $comando);
header('text: ' . urlencode($textoUsuario));
header('Cache-Control: no-cache');
header('X-Accel-Buffering: no');

// Limpiar búfer previo de PHP
if (ob_get_level() > 0) {
    ob_end_clean();
}

// 5. Ejecutar Piper mediante popen y hacer streaming por Chunks del audio sintetizado
$piperBin   = '/home/armando/htdocs/piper/piper/piper';
$modelPath  = '/home/armando/htdocs/piper/es_MX-claude-high.onnx';

$escapedText = escapeshellarg($textoParaAudio);
$cmd = "echo $escapedText | $piperBin --model $modelPath --output-raw 2>/dev/null";

$handle = popen($cmd, 'r');

if ($handle) {
    while (!feof($handle)) {
        $chunk = fread($handle, 4096);
        if ($chunk !== false && strlen($chunk) > 0) {
            echo $chunk;
            flush();
            @ob_flush();
        }
    }
    pclose($handle);
} else {
    http_response_code(500);
    echo "Error ejecutando Piper TTS";
}
exit;