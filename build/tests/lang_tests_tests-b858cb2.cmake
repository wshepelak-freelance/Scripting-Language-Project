add_test( sanity /home/bill_dev/Documents/freelance/github/Scripting-Language-Project/build/tests/lang_tests [==[--test-case=sanity]==])
set_tests_properties( sanity PROPERTIES WORKING_DIRECTORY /home/bill_dev/Documents/freelance/github/Scripting-Language-Project/build/tests LABELS)
set( lang_tests_TESTS sanity)
