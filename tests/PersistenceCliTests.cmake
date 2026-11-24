# Все файлы теста находятся в отдельной уникальной папке сборки.
string(RANDOM LENGTH 16 ALPHABET 0123456789abcdef nonce)
set(folder "${CMAKE_CURRENT_BINARY_DIR}/persistence-${nonce}")
file(MAKE_DIRECTORY "${folder}")
set(db "${folder}/моя база.db")
set(input "${folder}/input.txt")
function(run_session expected commands)
    file(WRITE "${input}" "${commands}")
    execute_process(COMMAND "${APP}" ${ARGN} --session INPUT_FILE "${input}"
        OUTPUT_VARIABLE output ERROR_VARIABLE error RESULT_VARIABLE code
        ENCODING UTF-8 TIMEOUT 10)
    if(NOT code EQUAL expected)
        message(FATAL_ERROR "Expected ${expected}, got ${code}: ${output} ${error}")
    endif()
    set(last "${output}${error}" PARENT_SCOPE)
endfunction()
function(expect text)
    string(FIND "${last}" "${text}" found)
    if(found EQUAL -1)
        message(FATAL_ERROR "Missing ${text}: ${last}")
    endif()
endfunction()

# Создаём правило, но не применяем его: загрузка не должна применить его сама.
run_session(0 "2\n2\nЕда\n3\n2\nИП Иванов\nПродукты\n1\n7\n${db}\n0\n"
    "${DEMO}" 2026-10)
expect("Состояние сохранено:")
run_session(0 "4\n0\n" --load "${db}" 2026-10)
expect("Загружено правил: 1")
expect("Еда: 120,00")
expect("1 | Точно «ИП Иванов»")
string(FIND "${last}" "1 — Сохранить и выйти" dirty)
if(NOT dirty EQUAL -1)
    message(FATAL_ERROR "Clean loaded state is marked dirty")
endif()

# Изменение, отмена выхода, сохранение и выход без повторного запроса пути.
run_session(0 "2\n2\nДом\n0\n3\n6\n0\n1\n" --load "${db}" 2026-10)
expect("Дом: 120,00")
expect("Состояние сохранено:")
run_session(0 "" --load "${db}" 2026-10 --report)
expect("Дом: 120,00")

# Отмена замены существующей базы сохраняет её прежнее содержимое.
run_session(0 "7\n${db}\n2\n0\n2\n" "${DEMO}" 2026-10)
expect("Сохранение отменено")
run_session(0 "" --load "${db}" 2026-10 --report)
expect("Дом: 120,00")

# Подтверждённая замена действительно заменяет весь снимок.
run_session(0 "7\n${db}\n1\n0\n" "${DEMO}" 2026-10)
run_session(0 "" --load "${db}" 2026-10 --report)
expect("Загружено правил: 0")
expect("Без категории: 120,00")

# Неуспешная запись: возвращаемся в меню, повторяем по другому пути.
set(second "${folder}/second.db")
run_session(0 "2\n2\nТест\n0\n1\n${folder}/missing/failed.db\n6\n7\n${second}\n0\n"
    "${DEMO}" 2026-10)
expect("Данные сеанса остаются в памяти")
expect("Тест: 120,00")
run_session(0 "" --load "${second}" 2026-10 --report)
expect("Тест: 120,00")

# EOF не имитирует успешное сохранение; база не создаётся сама.
run_session(3 "" "${DEMO}" 2026-10)
expect("без сохранения изменений")
run_session(1 "" --load "${folder}/absent.db" 2026-10 --report)
if(EXISTS "${folder}/absent.db")
    message(FATAL_ERROR "Missing load created a file")
endif()

# Бюджеты переживают перезапуск процесса, отмену и неуспешную запись.
run_session(0 "9\n1\nПродукты\n1000\n7\n0\n" --load "${db}" 2026-10)
run_session(0 "9\n3\n0\n" --load "${db}" 2026-10)
expect("Лимит: 1 000,00")
file(SHA256 "${db}" before)
run_session(0 "9\n1\nПродукты\n2000\n0\n2\n" --load "${db}" 2026-10)
file(SHA256 "${db}" after)
if(NOT before STREQUAL after)
    message(FATAL_ERROR "Discard changed saved budgets")
endif()
run_session(3 "9\n1\nПродукты\n2000\n" --load "${db}" 2026-10)
file(SHA256 "${db}" after)
if(NOT before STREQUAL after)
    message(FATAL_ERROR "EOF changed saved budgets")
endif()
# При следующем импорте лимиты берутся из того же источника, что пользовательские правила.
run_session(0 "9\n3\n7\n${folder}/missing/fail.db\n9\n3\n7\n${folder}/budgets.db\n0\n"
    "${DEMO}" 2026-10 --rules-from "${db}")
expect("Лимит: 1 000,00")
expect("Данные сеанса остаются в памяти")
run_session(0 "9\n3\n0\n" --load "${folder}/budgets.db" 2026-10)
expect("Лимит: 1 000,00")
run_session(0 "9\n2\nПродукты\n1\n0\n1\n" --load "${db}" 2026-10)
run_session(0 "9\n3\n0\n" --load "${db}" 2026-10)
expect("бюджеты не заданы")

# Удаляются только созданные этим тестом файлы, а не каталог с пользовательскими данными.
file(REMOVE "${db}" "${second}" "${folder}/budgets.db" "${input}")
