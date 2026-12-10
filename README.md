# Proyecto Asistente De Voz Viernes

En este proyecto se compone de dos partes principales, el codigo de arduino para la ESP32S3 T Display Touch de Lillygo y el codigo del servidor php que procesa los datos

### Servidor PHP

En la carpeta `/servidor_php` Esta el codigo del servidor php para el procesamiento del asistente

### Codigo Arduino

En la carpeta `/viernes` esta el proyecto para el Arduino IDE para nuestra esp32s3 T Display Touch de Lillygo

## Requisitos y configuración de PHP

`GroqTranscriber.php` utiliza propiedades tipadas (`private string $apiKey`), por lo que requiere PHP 7.4 o superior (recomendado PHP 8.1+).
Instala las extensiones necesarias en Debian/Ubuntu:

```zsh
sudo apt update
sudo apt install -y php-curl php-mbstring php-cli
# Si usas Apache:
sudo apt install -y libapache2-mod-php
# O si usas Nginx:
# sudo apt install -y php-fpm
```

## Permisos y propietario en Linux

El usuario del servidor web (www-data en Debian/Ubuntu; apache o nginx en RHEL/Fedora) necesita:
- Lectura y recorrido (r-x) en /var/www/html/proyecto/ y sus subcarpetas.
- Escritura (rwx) en servidor_php/uploads/ para guardar los .wav entrantes.
- Ejecución (+x) en el binario de piper y lectura en el modelo .onnx y .onnx.json.

Ejecuta estos comandos:

```zsh
# 1. Asignar propietario (www-data) a todo el proyecto
sudo chown -R www-data:www-data /var/www/html/proyecto

# 2. Permisos base: 755 para directorios, 644 para archivos
sudo find /var/www/html/proyecto -type d -exec chmod 755 {} \;
sudo find /var/www/html/proyecto -type f -exec chmod 644 {} \;

# 3. Permiso de escritura para la carpeta de subidas
sudo chmod 775 /var/www/html/proyecto/servidor_php/uploads

# 4. Permiso de ejecución para el binario de Piper (ajusta la ruta si está en subcarpeta)
sudo chmod 755 /var/www/html/proyecto/piper/piper

# 5. Restringir lectura de .env solo al propietario y grupo (www-data)
sudo chmod 640 /var/www/html/proyecto/servidor_php/.env

```