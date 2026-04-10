#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
MOUNT_DIR="$SCRIPT_DIR/prueba"
FS_EXEC="$SCRIPT_DIR/fisopfs"
IMG_FILE="$SCRIPT_DIR/data.fisop"
LOG_FILE="$SCRIPT_DIR/fisopfs.log"

FUSE_PID=""

VERDE="\033[1;32m"
ROJO="\033[1;31m"
AZUL="\033[1;34m"
CYAN="\e[36m"
RESET="\033[0m"

# ---------------------------------------------------------------
# 
# ---------------------------------------------------------------
function log_test()  { echo -e "\n${AZUL}[TEST]${RESET} $1"; }
function log_info()  { echo -e "\n${AZUL}[INFO]${RESET} $1"; }
function log_pass()  { echo -e "${VERDE}[PASÓ] ✔️ ${RESET} $1"; }
function log_fail()  { echo -e "${ROJO}[FALLÓ] ❌ ${RESET} $1"; }

# ---------------------------------------------------------------
# Funciones del FS
# ---------------------------------------------------------------
function montar_fs() {
    log_info "Montando filesystem en $MOUNT_DIR usando $IMG_FILE"

    if mountpoint -q "$MOUNT_DIR"; then
        log_info "Ya estaba montado."
        return
    fi

    # Asegurar que existe archivo de persistencia
    if [ ! -f "$IMG_FILE" ]; then
        log_info "No existe $IMG_FILE → Creando archivo vacío"
        touch "$IMG_FILE"
    fi

    "$FS_EXEC" --filedisk="$IMG_FILE" "$MOUNT_DIR" -f -d >"$LOG_FILE" 2>&1 &
    FUSE_PID=$!

    sleep 1

    if ! mountpoint -q "$MOUNT_DIR"; then
        log_fail "No se pudo montar. Últimos logs:"
        sed -n '1,200p' "$LOG_FILE" || true
        exit 1
    fi
}

function desmontar_fs() {
    log_info "Desmontando..."

    if mountpoint -q "$MOUNT_DIR"; then
        fusermount3 -u "$MOUNT_DIR" 2>/dev/null || umount "$MOUNT_DIR" 2>/dev/null || true
    fi

    if [ -n "$FUSE_PID" ]; then
        kill "$FUSE_PID" 2>/dev/null || true
        FUSE_PID=""
    fi
    sleep 1
}

function reiniciar_fs() {
    desmontar_fs
    montar_fs
}

# ---------------------------------------------------------------
# INICIO PRUEBAS
# ---------------------------------------------------------------
echo -e "${CYAN}\n===== Montando FS en $MOUNT_DIR =====${RESET}"

montar_fs

#
# SECCIÓN 1 — CREACIÓN Y PERSISTENCIA
#
echo -e "${CYAN}\n===== SECCIÓN 1: Creación, directorios y persistencia =====${RESET}"

log_test "Creando archivos..."
touch "$MOUNT_DIR/a.txt"
touch "$MOUNT_DIR/b.txt"

[[ -f "$MOUNT_DIR/a.txt" ]] && log_pass "a.txt creado" || log_fail "Error creando a.txt"

log_test "Creando directorios..."
mkdir "$MOUNT_DIR/dir1"
mkdir -p "$MOUNT_DIR/dir1/dir2/dir3"

[[ -d "$MOUNT_DIR/dir1/dir2" ]] && log_pass "Directorios creados" || log_fail "Error en directorios"

log_test "Creando archivos dentro de subdir..."
touch "$MOUNT_DIR/dir1/x.txt"

# Persistencia
log_test "Reiniciando para verificar persistencia..."
reiniciar_fs

[[ -f "$MOUNT_DIR/a.txt" && -d "$MOUNT_DIR/dir1/dir2/dir3" ]] \
    && log_pass "Persistencia OK tras remonte" \
    || log_fail "Persistencia falló"

#
# SECCIÓN 2 — ESCRITURA, LECTURA Y BINARIOS
#
echo -e "${CYAN}\n===== SECCIÓN 2: Escritura, lectura y binarios =====${RESET}"

echo "Linea 1" > "$MOUNT_DIR/txt.txt"
echo "Linea 2" >> "$MOUNT_DIR/txt.txt"

grep "Linea 2" "$MOUNT_DIR/txt.txt" &>/dev/null \
    && log_pass "Append OK" \
    || log_fail "Append falló"

log_test "Copiando binario..."
cp /bin/true "$MOUNT_DIR/true_bin"

cmp /bin/true "$MOUNT_DIR/true_bin" &>/dev/null \
    && log_pass "Binario copiado OK" \
    || log_fail "Binario corrupto"

log_test "Reiniciando para probar persistencia..."
reiniciar_fs

[[ -f "$MOUNT_DIR/txt.txt" && -f "$MOUNT_DIR/true_bin" ]] \
    && log_pass "Persistencia de archivos OK" \
    || log_fail "Persistencia falló"

cmp /bin/true "$MOUNT_DIR/true_bin" &>/dev/null \
    && log_pass "Binario sigue intacto" \
    || log_fail "Binario dañado tras remonte"

#
# SECCIÓN 3 — STATS
#
echo -e "${CYAN}\n===== SECCIÓN 3: Timestamps y atributos =====${RESET}"

log_test "Creando archivo para probar estadísticas..."
touch "$MOUNT_DIR/archivo_stats.txt"
sleep 1

log_test "Leyendo timestamps iniciales..."
ATIME_BEFORE=$(stat -c %X "$MOUNT_DIR/archivo_stats.txt")
MTIME_BEFORE=$(stat -c %Y "$MOUNT_DIR/archivo_stats.txt")
echo "before: atime=$ATIME_BEFORE mtime=$MTIME_BEFORE"

log_test "Modificando contenido del archivo para cambiar st_mtime..."
echo "Contenido de prueba" > "$MOUNT_DIR/archivo_stats.txt"
sleep 1

MTIME_AFTER_WRITE=$(stat -c %Y "$MOUNT_DIR/archivo_stats.txt")
echo "after write: mtime=$MTIME_AFTER_WRITE"

if [[ "$MTIME_AFTER_WRITE" -gt "$MTIME_BEFORE" ]]; then
  log_pass "st_mtime se actualizó correctamente tras modificación"
else
  log_fail "st_mtime NO se actualizó tras modificación (before=$MTIME_BEFORE after=$MTIME_AFTER_WRITE)"
fi

log_test "Accediendo al archivo para cambiar st_atime..."
ATIME_BEFORE_READ=$(stat -c %X "$MOUNT_DIR/archivo_stats.txt")
cat "$MOUNT_DIR/archivo_stats.txt" > /dev/null
sleep 1
ATIME_AFTER_READ=$(stat -c %X "$MOUNT_DIR/archivo_stats.txt")
echo "after read: atime=$ATIME_AFTER_READ"

if [[ "$ATIME_AFTER_READ" -gt "$ATIME_BEFORE_READ" ]]; then
  log_pass "st_atime se actualizó correctamente tras lectura"
else
  log_fail "st_atime NO se actualizó tras lectura (before=$ATIME_BEFORE_READ after=$ATIME_AFTER_READ)"
fi

# Reiniciar y verificar persistencia de mtime/atime relativos
log_test "Desmontando y montando nuevamente para verificar persistencia de estadísticas..."
MTIME_PERSISTE=$(stat -c %Y "$MOUNT_DIR/archivo_stats.txt")
ATIME_PERSISTE=$(stat -c %X "$MOUNT_DIR/archivo_stats.txt")

[[ "$MTIME_PERSISTE" -eq "$MTIME_AFTER_WRITE" ]] && log_pass "Persistencia: st_mtime conservado tras remontar" || log_fail "Persistencia: st_mtime cambiado (esperado $MTIME_AFTER_WRITE, obtuvo $MTIME_PERSISTE)"
[[ "$ATIME_PERSISTE" -ge "$ATIME_AFTER_READ" ]] && log_pass "Persistencia: st_atime conservado tras remontar" || log_fail "Persistencia: st_atime NO persistió"

#
# Final
#
echo -e "${CYAN}\n===== PRUEBAS COMPLETADAS =====${RESET}"

desmontar_fs
