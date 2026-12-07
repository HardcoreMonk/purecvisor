                          
                                                                               
                                                                     
                                                                      
                            
 
                      
                                                           
                                     
import contextlib
import io
import shutil
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
import check_rpc_string_getter as gate              

REAL_ROOT = Path(__file__).resolve().parents[2]
RAW_LINE = '\nstatic const gchar *_probe(JsonObject *params) { return json_object_get_string_member(params, "probe"); }\n'


@contextlib.contextmanager
def _copy_of_tree():
                                                             
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        for rel in gate.request_files(REAL_ROOT) + [gate.BASELINE_REL]:
            dst = root / rel
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(REAL_ROOT / rel, dst)
        saved = gate.ROOT
        gate.ROOT = root
        try:
            yield root
        finally:
            gate.ROOT = saved


def _main_rc():
    out = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        rc = gate.main([])
    return rc, out.getvalue()


def test_current_tree_passes():
                                                 
    with _copy_of_tree():
        rc, out = _main_rc()
    assert rc == 0 and "WARN" not in out, out


def test_one_more_raw_call_fails():
                                                             
    with _copy_of_tree() as root:
        target = root / "src/modules/dispatcher/handler_auth.c"
        target.write_text(target.read_text() + RAW_LINE)
        rc, out = _main_rc()
    assert rc == 1 and "handler_auth.c" in out, out


def test_raw_call_in_new_request_file_fails():
                                                            
    with _copy_of_tree() as root:
        (root / "src/api/rest_probe_new.c").write_text(RAW_LINE.replace("params", "body"))
        rc, out = _main_rc()
    assert rc == 1 and "rest_probe_new.c" in out, out


def test_typed_helper_is_not_counted():
                                          
    with _copy_of_tree() as root:
        target = root / "src/modules/dispatcher/handler_auth.c"
        target.write_text(target.read_text() + RAW_LINE.replace(
            'json_object_get_string_member(params, "probe")', 'pcv_rpc_params_get_string(params, "probe")'))
        rc, out = _main_rc()
    assert rc == 0, out


def test_fewer_calls_warn_and_tighten():
                                                     
    with _copy_of_tree() as root:
        target = root / "src/modules/dispatcher/handler_overlay.c"
        text = target.read_text()
        idx = text.index("json_object_get_string_member(p,")
        target.write_text(text[:idx] + "pcv_rpc_params_get_string(p," + text[idx + len("json_object_get_string_member(p,"):])
        rc, out = _main_rc()
        assert rc == 0 and "WARN" in out and "handler_overlay.c" in out, out
        with contextlib.redirect_stdout(io.StringIO()):
            gate.tighten(root)
        rc, out = _main_rc()
    assert rc == 0 and "WARN" not in out, out


def test_self_test_passes():
    with contextlib.redirect_stdout(io.StringIO()):
        assert gate.self_test() == 0


if __name__ == "__main__":
    tests = [
        test_current_tree_passes,
        test_one_more_raw_call_fails,
        test_raw_call_in_new_request_file_fails,
        test_typed_helper_is_not_counted,
        test_fewer_calls_warn_and_tighten,
        test_self_test_passes,
    ]
    failed = 0
    for t in tests:
        try:
            t()
            print(f"PASS {t.__name__}")
        except AssertionError as e:
            failed += 1
            print(f"FAIL {t.__name__}: {e}")
    if failed:
        print(f"{failed}/{len(tests)} FAILED")
        sys.exit(1)
    print(f"OK ({len(tests)}/{len(tests)} passed)")
    sys.exit(0)
