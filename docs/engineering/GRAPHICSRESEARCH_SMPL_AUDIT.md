# D:\GraphicsResearch SMPL Audit

## Finding

`D:\GraphicsResearch` is an older one-commit checkout of the ZD_ECN repository. Its tracked source is the Android compute benchmark (`android_compute_benchmark`) and contains MLP benchmark shaders and JNI timing code. It does not contain:

- an SMPL body mesh or `v_template`;
- SMPL faces, LBS weights, pose/shape blendshapes, or parent buffers;
- a skeleton renderer or skin shader;
- a body camera/viewport path;
- `skin_rendering` or `android_smpl_app`.

The local `data/smpl_data/smpl_data.npz` contains SURREAL/MoSh pose and translation sequences plus a joint regressor. Its download script states that access requires acceptance of license terms. It is not suitable for redistribution into the CLO3D repository without confirming those terms.

The installed `android_compute_benchmark/.venv/Lib/site-packages/smplx` directory is the SMPL-X Python loader/software package. Its metadata explicitly describes the model/software license as non-commercial scientific research and instructs users to download the model separately. It is not the body model itself and cannot produce a body mesh without the missing model files.

## Reference assets found elsewhere

The newer public ZD_ECN checkout has a separate `skin_rendering` tree with a 6,890-vertex SMPL GPU pipeline and files such as `v_template_f32.bin`, `faces_u16.bin`, `lbs_weights_values_f32.bin`, `posedirs_207_f16.bin`, `shapedirs_10_f16.bin`, `parents_i32.bin`, and the `smpl_skinning.comp`/`skin.frag` shaders. Its `metadata.json` identifies the source model as `basicModel_neutral_lbs_10_207_0_v1.0.0.pkl` and references `smplx`/Meshcapade data.

The checked-out ZD_ECN repository has no root `LICENSE` or `COPYING` file establishing redistribution rights for those model/texture assets. They are therefore not copied into `D:\clo3d`.

## CLO3D decision

The current project keeps the CC0 Antonia mesh and its independently written native motion/rendering path. A real SMPL renderer can be enabled after the user supplies a licensed SMPL asset package and confirms its redistribution terms. At that point the required adapter boundary is:

`SMPL asset package -> HumanCharacter mesh/skeleton -> pose evaluator -> skin deformation -> CPU body collision -> cloth renderer`

No GPU deforming-body collision is implied by this adapter.
