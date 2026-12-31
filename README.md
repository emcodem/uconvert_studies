# UConvert studies

Goal: **preserve the studies** behind UConvert's processing choices (scalers, and later others): the measured pages
with their pictures and the decisions taken from them, outside the code repository, where they would be too large.

Each study is a self-contained HTML page with its images beside it and an md file that explains it. The pages open
directly in the browser through GitHub Pages, or offline from a clone.

## Page index

| study | page | about | decision |
|---|---|---|---|
| Scaling / Up | [CudaConvolution_VS_Spline.html](https://emcodem.github.io/uconvert_studies/Scaling/Up/study/CudaConvolution_VS_Spline.html) ([md](Scaling/Up/study/CudaConvolution_VS_Spline.md)) | upscaling 576p / 720p -> 1080p and 1080p -> 2160p: CudaConvolution `balanced` vs Spline36 / Spline64, Lanczos, Bicubic | UConvert keeps Spline36Resize for upscaling (2026-12-17) |
| Scaling / Down | [CudaConvolution_VS_Spline.html](https://emcodem.github.io/uconvert_studies/Scaling/Down/study/CudaConvolution_VS_Spline.html) ([md](Scaling/Down/study/CudaConvolution_VS_Spline.md)) | downscaling UHD -> 1080p and UHD 50p -> 1080i25: CudaConvolution `balanced`, Spline36, LanczosResize at the length of balanced (taps=9) and long (taps=20), DTL's LinProg kernel, anti-ringing clamp; measurements, an estimate of how visible the differences are, EBU Tech 3384 and R 103 | open: no limits set yet, eye test pending |

## Layout

`<topic>/<direction>/study/<name>.html` + `<name>.md`, pictures in `study/images/`. Scripts of a study in `<topic>/<direction>/tools/`.
Shared tools in `tools/`: [ScalerChart](tools/ScalerChart/README.md), AviSynth+ / VapourSynth filters that draw the
EBU Tech 3384 test chart and measure a scaler against every statement of the document.
