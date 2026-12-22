# FFmpeg (LGPL, enlazado de forma dinamica) para el video. Se pasa con -DTXSTUDIO_FFMPEG_DIR=<carpeta con include, lib y bin>;
# herramientas\compilar-studio.ps1 la descarga y comprueba su SHA-256. Sin el, la app funciona sin importar video.
# Solo se usan cinco bibliotecas: ni avfilter ni avdevice.
set(TXSTUDIO_FFMPEG_DIR "" CACHE PATH "FFmpeg LGPL compartido (include, lib, bin)")
set(TXSTUDIO_FFMPEG_DLLS avcodec-62 avformat-62 avutil-60 swresample-6 swscale-9)
set(TXSTUDIO_FFMPEG 0)

if(WIN32 AND EXISTS "${TXSTUDIO_FFMPEG_DIR}/include/libavformat/avformat.h")
    # Nunca una compilacion GPL ni «nonfree»
    file(STRINGS "${TXSTUDIO_FFMPEG_DIR}/LICENSE.txt" _lic LIMIT_COUNT 3)
    if(NOT _lic MATCHES "LESSER GENERAL PUBLIC LICENSE")
        message(FATAL_ERROR "FFmpeg tiene que ser la compilacion LGPL: ${TXSTUDIO_FFMPEG_DIR}")
    endif()
    set(TXSTUDIO_FFMPEG 1)
    message(STATUS "TxSound Studio: video con FFmpeg (${TXSTUDIO_FFMPEG_DIR})")
else()
    message(STATUS "TxSound Studio: sin FFmpeg, no se puede importar video")
endif()

function(txs_ffmpeg target)
    target_compile_definitions(${target} PRIVATE TXS_FFMPEG=${TXSTUDIO_FFMPEG})
    if(TXSTUDIO_FFMPEG)
        target_include_directories(${target} PRIVATE "${TXSTUDIO_FFMPEG_DIR}/include")
        target_link_directories(${target} PRIVATE "${TXSTUDIO_FFMPEG_DIR}/lib")
        target_link_libraries(${target} PRIVATE avcodec avformat avutil swresample swscale)
        foreach(_d ${TXSTUDIO_FFMPEG_DLLS})
            add_custom_command(TARGET ${target} POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${TXSTUDIO_FFMPEG_DIR}/bin/${_d}.dll" "$<TARGET_FILE_DIR:${target}>")
        endforeach()
    endif()
endfunction()
