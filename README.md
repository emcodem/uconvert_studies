# UConvert studies

Goal: **preserve the studies** behind UConvert's processing choices (scalers, and later others): the measured pages
with their pictures and the decisions taken from them, outside the code repository, where they would be too large.

Each study is a self-contained HTML page with its images beside it and an md file that explains it. The pages open
directly in the browser through GitHub Pages, or offline from a clone.

## Page index

| study | page | about | decision |
|---|---|---|---|
| Scaling / Up | [CudaConvolution_VS_Spline.html](https://emcodem.github.io/uconvert_studies/Scaling/Up/study/CudaConvolution_VS_Spline.html) ([md](Scaling/Up/study/CudaConvolution_VS_Spline.md)) | upscaling 576p / 720p -> 1080p and 1080p -> 2160p: CudaConvolution `balanced` vs Spline36 / Spline64, Lanczos, Bicubic | UConvert upscales with Spline64Resize (2026-12-17) |

## Layout

`<topic>/<direction>/study/<name>.html` + `<name>.md`, pictures in `study/images/`.
